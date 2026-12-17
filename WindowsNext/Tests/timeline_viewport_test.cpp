#include "timeline_av_check.hpp"
#include "../Source/AppShell/timeline_viewport.hpp"
#include <cassert>
#include <cstdint>
#include <map>

namespace {
mtb::RgbaImage picture(unsigned width,unsigned height,std::uint8_t tint){
 mtb::RgbaImage image;image.width=width;image.height=height;
 image.pixels.assign(std::size_t(width)*height*4,tint);
 return image;
}
// 25 frames a second, so each frame covers 40 ms.
struct Source final:mtb::app::TimelineMediaSource {
 std::map<std::uint64_t,unsigned> open_videos;
 unsigned image_loads=0,frames=0,seeks=0;
 std::uint64_t unavailable_video=0,frame_end=0;
 std::uint64_t video_frame_end_ms(std::uint64_t)const override{return frame_end;}
 bool fail_image=false,fail_open=false,fail_frame=false,fail_seek=false;
 bool load_image(std::uint64_t asset_id,mtb::RgbaImage& image)override{
  ++image_loads;
  if(fail_image)return false;
  image=picture(32,32,static_cast<std::uint8_t>(asset_id));
  return true;
 }
 bool open_video(std::uint64_t asset_id)override{
  if(fail_open)return false;
  ++open_videos[asset_id];return true;
 }
 bool seek_video(std::uint64_t asset_id,std::uint64_t)override{++seeks;return !fail_seek&&open_videos.count(asset_id);}
 bool video_frame(std::uint64_t asset_id,std::uint64_t source_position_ms,mtb::RgbaImage& frame,std::uint64_t& frame_position_ms)override{
  ++frames;
  if(fail_frame||asset_id==unavailable_video||!open_videos.count(asset_id))return false;
  frame_position_ms=source_position_ms/40*40;
  frame=picture(64,48,static_cast<std::uint8_t>(asset_id));
  return true;
 }
 void close_video(std::uint64_t asset_id)noexcept override{
  const auto found=open_videos.find(asset_id);
  if(found!=open_videos.end()&&!--found->second)open_videos.erase(found);
 }
};
}

int main(){
 using namespace mtb::sim_make;
 AssetCatalog assets;
 for(std::uint64_t id:{1,2,3,4})
  assert(assets.add({id,EngineId::Platformer,id%2==0?AssetKind::Image:AssetKind::Video,"Asset "+std::to_string(id),"Assets/a"+std::to_string(id)+".png","",AssetState::Imported}));
 MediaTimeline timeline;
 assert(timeline.add({10,1,1,MediaClipKind::Video,0,0,1000,""},assets));
 assert(timeline.add({20,2,2,MediaClipKind::Image,0,0,2000,""},assets));
 assert(timeline.add({30,3,2,MediaClipKind::Image,2500,0,500,""},assets));
 MediaTimelinePlayback clock(&timeline);
 MediaTimelineVideoSync video;
 MediaTimelineImageSync images;
 Source source;
 mtb::app::TimelineViewport viewport(&source);
 auto update=[&]{
  const bool video_ok=video.update(clock,viewport);
  return images.update(clock,viewport)&&video_ok;
 };

 assert(check_timeline_av(viewport,[&](unsigned ms){
  return viewport.showing_video()&&viewport.drift_ms()==ms%40;
 }));
 // Nothing shows while the clock is stopped.
 assert(update()&&!viewport.showing());

 // Playing: the video clip owns the viewport even though a still is active too.
 assert(clock.play()&&update());
 assert(viewport.showing()&&viewport.showing_video()&&viewport.frame().width==64);
 assert(viewport.drift_ms()==0&&source.open_videos.size()==1);
 const auto first=viewport.revision();
 // A hidden still changing must not trigger another video upload.
 viewport.hide(20);
 assert(viewport.revision()==first);
 assert(viewport.show({20,2,2})&&viewport.revision()==first);
 assert(viewport.showing_video()&&viewport.frame().pixels[0]==1);

 // A frame mid-interval keeps the frame that covers it, and reports the lag.
 source.frame_end=520;
 assert(clock.seek(500)&&update());
 assert(viewport.drift_ms()==500-480&&viewport.revision()>first);

 // Seeking inside the clip asks the decoder to seek, not to reopen.
 assert(source.seeks>0&&source.open_videos.begin()->second==1);

 // Reuse one decoded frame until its exclusive end. A seek within the
 // same interval must still ask the decoder to refresh the picture.
 const auto decoded=source.frames;
 const auto revision=viewport.revision();
 clock.advance(19);
 assert(update()&&source.frames==decoded&&viewport.revision()==revision&&viewport.drift_ms()==39);
 assert(clock.seek(518)&&update()&&source.frames==decoded+1&&viewport.drift_ms()==38);
 source.frame_end=0;
 clock.advance(2);
 assert(update()&&source.frames==decoded+2&&viewport.drift_ms()==0);
 // Sources that do not supply frame boundaries continue receiving every tick.
 clock.advance(1);
 assert(update()&&source.frames==decoded+3&&viewport.drift_ms()==1);

 // Past the video clip the still takes over, with no stale video frame left.
 assert(clock.seek(1200)&&update());
 assert(viewport.showing()&&!viewport.showing_video()&&viewport.frame().width==32);
 assert(source.open_videos.empty()&&viewport.drift_ms()==0);

 // Between stills nothing shows; the later still then shows on its own.
 assert(clock.seek(2200)&&update()&&!viewport.showing());
 assert(clock.seek(2600)&&update()&&viewport.showing()&&viewport.frame().pixels[0]==2);

 clock.pause();
 assert(update()&&viewport.showing()&&!viewport.showing_video());
 assert(clock.seek(300)&&update()&&viewport.showing_video());
 assert(clock.seek(2600)&&update()&&!viewport.showing_video()&&viewport.showing());
 assert(clock.play()&&update());

 // A still is loaded once while it stays on screen.
 const auto loads=source.image_loads;
 assert(clock.seek(2700)&&update()&&source.image_loads==loads);

 // Two stills at once: the lower clip id wins whichever order they arrive in.
 assert(timeline.add({25,4,4,MediaClipKind::Image,2500,0,500,""},assets));
 assert(clock.seek(2800)&&update()&&viewport.frame().pixels[0]==4);

 // A decoder that cannot produce a frame invalidates the clip and is retried.
 assert(timeline.remove(25)&&clock.seek(100));
 source.fail_frame=true;
 assert(!update()&&!viewport.showing_video()&&source.open_videos.empty());
 source.fail_frame=false;
 assert(update()&&viewport.showing_video());

 // If the foreground decoder fails, show the other video on this same tick.
 assert(timeline.add({11,4,3,MediaClipKind::Video,0,0,1000,""},assets));
 assert(update()&&viewport.frame().pixels[0]==1);
 source.unavailable_video=1;
 clock.advance(16);
 assert(!update()&&viewport.showing_video()&&viewport.frame().pixels[0]==3);
 source.unavailable_video=0;
 assert(update()&&viewport.frame().pixels[0]==1);
 assert(timeline.remove(11)&&update());

 // Without a decoder, stills and the rest of the timeline keep working.
 struct Stills final:mtb::app::TimelineMediaSource {
  bool load_image(std::uint64_t,mtb::RgbaImage& image)override{image=picture(16,16,9);return true;}
 } stills;
 viewport.set_source(&stills);
 video.close_all(viewport);images.hide_all(viewport);
 assert(!viewport.showing());
 assert(!update()&&viewport.showing()&&!viewport.showing_video()&&viewport.frame().width==16);

 // Replacing the project drops everything and closes the decoder.
 viewport.set_source(&source);
 video.close_all(viewport);images.hide_all(viewport);
 assert(clock.seek(100)&&update()&&viewport.showing_video());
 viewport.clear();
 assert(!viewport.showing()&&source.open_videos.empty()&&viewport.frame().pixels.empty());

 // An unopened clip reports failure rather than showing something stale.
 assert(!viewport.present(10,0)&&!viewport.seek(10,0));
 source.fail_open=true;
 assert(!viewport.open({10,1,0}));
}
