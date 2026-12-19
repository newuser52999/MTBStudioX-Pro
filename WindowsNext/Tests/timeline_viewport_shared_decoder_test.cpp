// Two timeline clips cut from one video file share one decoder in the Windows
// source. The hidden clip must not pull that decoder back and forth every tick,
// and must show the right frame when it takes over the viewport.
#include "../Source/AppShell/timeline_viewport.hpp"
#include <cassert>
#include <cstdint>
#include <map>
#include <string>

namespace {
mtb::RgbaImage picture(std::uint8_t tint){
 mtb::RgbaImage image;image.width=8;image.height=8;
 image.pixels.assign(8*8*4,tint);
 return image;
}
// Models WindowsTimelineMediaSource: one reader per asset, 25 frames a second.
// The reader only decodes forward, so a request behind it or more than a
// second ahead costs a seek. A reader that was seeked elsewhere and asked to
// continue without a seek decodes from where it was left (the wrong frame).
struct SharedSource final:mtb::app::TimelineMediaSource {
 struct Reader { unsigned users=0,seeks=0,frames=0; std::uint64_t position=0,last_end=0; };
 std::map<std::uint64_t,Reader> readers;
 bool auto_seek=true; // false: a strict decoder that needs explicit seeks
 bool load_image(std::uint64_t,mtb::RgbaImage&)override{return false;}
 bool open_video(std::uint64_t id)override{++readers[id].users;return true;}
 bool seek_video(std::uint64_t id,std::uint64_t ms)override{
  auto found=readers.find(id);if(found==readers.end())return false;
  ++found->second.seeks;found->second.position=ms;return true;
 }
 bool video_frame(std::uint64_t id,std::uint64_t ms,mtb::RgbaImage& frame,std::uint64_t& frame_ms)override{
  auto found=readers.find(id);if(found==readers.end())return false;
  auto& r=found->second;++r.frames;
  if(ms<r.position||ms-r.position>1000){
   if(auto_seek){++r.seeks;r.position=ms;}
   else ms=r.position; // decodes on from the stale position
  }
  r.position=ms;
  frame_ms=ms/40*40;r.last_end=frame_ms+40;
  frame=picture(static_cast<std::uint8_t>(id));
  return true;
 }
 std::uint64_t video_frame_end_ms(std::uint64_t id)const override{
  auto found=readers.find(id);return found==readers.end()?0:found->second.last_end;
 }
 void close_video(std::uint64_t id)noexcept override{
  auto found=readers.find(id);
  if(found!=readers.end()&&!--found->second.users)readers.erase(found);
 }
};

struct Rig {
 mtb::sim_make::AssetCatalog assets;
 mtb::sim_make::MediaTimeline timeline;
 mtb::sim_make::MediaTimelinePlayback clock{&timeline};
 mtb::sim_make::MediaTimelineVideoSync sync;
 SharedSource source;
 mtb::app::TimelineViewport viewport{&source};
 Rig(){
  using namespace mtb::sim_make;
  for(std::uint64_t id:{1,2})
   assert(assets.add({id,EngineId::Platformer,AssetKind::Background,"Video "+std::to_string(id),"Assets/v"+std::to_string(id)+".mp4","",AssetState::Imported}));
 }
 bool add(std::uint64_t clip,std::uint64_t asset,std::uint64_t start,std::uint64_t in,std::uint64_t length){
  return timeline.add({clip,clip,asset,mtb::sim_make::MediaClipKind::Video,start,in,length,""},assets);
 }
 bool update(){return sync.update(clock,viewport);}
};
}

int main(){
 // Clip 10 shows the start of the file; clip 20 overlaps it with a later part
 // of the same file and takes over when clip 10 ends at 1000 ms.
 {
  Rig rig;
  assert(rig.add(10,1,0,0,1000)&&rig.add(20,1,0,5000,3000));
  assert(rig.clock.play()&&rig.update());
  assert(rig.viewport.showing_video()&&rig.viewport.drift_ms()==0);
  auto& reader=rig.source.readers.at(1);
  assert(reader.users==2);
  const auto seeks=reader.seeks;
  for(unsigned tick=0;tick<59;++tick){
   rig.clock.advance(16);
   assert(rig.update());
   assert(rig.viewport.showing_video()&&rig.viewport.frame().pixels[0]==1);
   const auto t=rig.clock.position_ms();
   assert(rig.viewport.drift_ms()==static_cast<std::int64_t>(t%40));
  }
  // Before, every tick decoded both positions and seeked twice (118 seeks).
  assert(reader.seeks==seeks);
  // The decoder only decoded for the shown clip, once per 40 ms frame.
  assert(reader.frames<=30);

  // Clip 10 ends: clip 20 seeks once and shows source 5000 + elapsed.
  assert(rig.clock.seek(1000)&&rig.update());
  assert(rig.viewport.showing_video()&&rig.source.readers.at(1).users==1);
  assert(rig.source.readers.at(1).position==6000);
  assert(rig.viewport.drift_ms()==0);
  const auto after=rig.source.readers.at(1).seeks;
  for(unsigned tick=0;tick<30;++tick){rig.clock.advance(16);assert(rig.update());}
  assert(rig.source.readers.at(1).seeks==after);
  assert(rig.source.readers.at(1).position==6000+30*16);
 }

 // A strict decoder that does not seek on its own: the parked clip must seek
 // before it decodes, or it would continue from clip 10's position.
 {
  Rig rig;rig.source.auto_seek=false;
  assert(rig.add(10,1,0,0,1000)&&rig.add(20,1,0,5000,3000));
  assert(rig.clock.play()&&rig.update());
  for(unsigned tick=0;tick<62;++tick){rig.clock.advance(16);assert(rig.update());}
  assert(rig.clock.position_ms()==992);
  rig.clock.advance(16);
  assert(rig.update()&&rig.viewport.showing_video());
  const auto t=rig.clock.position_ms(); // 1008: clip 20 is at 5000 + 1008
  assert(rig.source.readers.at(1).position==5000+t);
  assert(rig.viewport.drift_ms()==static_cast<std::int64_t>((5000+t)%40));
 }

 // A hidden clip from a different file still decodes in step, so it is ready.
 {
  Rig rig;
  assert(rig.add(10,1,0,0,1000)&&rig.add(20,2,0,0,2000));
  assert(rig.clock.play()&&rig.update());
  const auto hidden=rig.source.readers.at(2).frames;
  for(unsigned tick=0;tick<10;++tick){rig.clock.advance(16);assert(rig.update());}
  assert(rig.source.readers.at(2).frames==hidden+10);
  assert(rig.viewport.frame().pixels[0]==1);
 }

 // Two hidden clips sharing a file behind a clip from another file: the lower
 // of the two drives the shared decoder and the other stays parked. After a
 // seek past the shown clip the lower shared clip shows, and once it ends the
 // parked one seeks once to its own position.
 {
  Rig rig;
  assert(rig.add(5,2,0,0,500)&&rig.add(10,1,0,0,1000)&&rig.add(20,1,0,4000,3000));
  assert(rig.clock.play()&&rig.update());
  assert(rig.viewport.frame().pixels[0]==2);
  for(unsigned tick=0;tick<20;++tick){rig.clock.advance(16);assert(rig.update());}
  assert(rig.source.readers.at(1).seeks==0);
  assert(rig.clock.seek(600)&&rig.update());
  assert(rig.viewport.frame().pixels[0]==1&&rig.viewport.drift_ms()==600%40);
  const auto seeks=rig.source.readers.at(1).seeks;
  assert(rig.source.readers.at(1).position==600);
  for(unsigned tick=0;tick<20;++tick){rig.clock.advance(16);assert(rig.update());}
  assert(rig.source.readers.at(1).seeks==seeks);
  assert(rig.clock.seek(1500)&&rig.update());
  assert(rig.viewport.frame().pixels[0]==1&&rig.source.readers.at(1).position==5500);
  assert(rig.source.readers.at(1).seeks==seeks+1);
 }

 // Seeking the timeline seeks the shown clip only; the parked clip seeks when
 // it next decodes. Closing and clearing forget parked clips.
 {
  Rig rig;
  assert(rig.add(10,1,0,0,1000)&&rig.add(20,1,0,5000,3000));
  assert(rig.clock.play()&&rig.update());
  const auto seeks=rig.source.readers.at(1).seeks;
  assert(rig.clock.seek(400)&&rig.update());
  assert(rig.source.readers.at(1).seeks==seeks+1&&rig.source.readers.at(1).position==400);
  assert(rig.viewport.drift_ms()==0);
  assert(rig.timeline.remove(10)&&rig.update());
  assert(rig.source.readers.at(1).position==5400&&rig.viewport.frame().pixels[0]==1);
  rig.viewport.clear();
  assert(rig.source.readers.empty()&&!rig.viewport.showing());
  // An unopened clip still reports failure.
  assert(!rig.viewport.seek(20,0)&&!rig.viewport.present(20,0));
 }
 return 0;
}
