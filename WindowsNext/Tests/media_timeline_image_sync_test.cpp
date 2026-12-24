#include "../Source/AppShell/timeline_viewport.hpp"
#include "../Source/Core/media_timeline_image_sync.hpp"
#include <map>
struct Sink final:mtb::sim_make::MediaImageSink{
 std::map<std::uint64_t,mtb::sim_make::MediaImageCommand> visible;
 unsigned shows=0,hides=0;bool fail=false;
 bool show(const mtb::sim_make::MediaImageCommand& c)override{++shows;if(fail)return false;visible[c.clip_id]=c;return true;}
 void hide(std::uint64_t id)noexcept override{++hides;visible.erase(id);}
};
int main(){
 using namespace mtb::sim_make;
 AssetCatalog assets;
 if(!assets.add({1,EngineId::Fighting,AssetKind::Background,"Poster","poster.png","p",AssetState::Imported})||
    !assets.add({2,EngineId::Fighting,AssetKind::Background,"Overlay","overlay.png","o",AssetState::Imported})||
    !assets.add({3,EngineId::Fighting,AssetKind::Audio,"Music","music.wav","a",AssetState::Imported}))return 1;
 MediaTimeline timeline;
 if(!timeline.add({10,1,1,MediaClipKind::Image,0,0,2000,{}},assets)||
    !timeline.add({11,2,2,MediaClipKind::Image,1000,0,1500,{}},assets)||
    !timeline.add({12,3,3,MediaClipKind::Audio,0,0,4000,{}},assets))return 2;
 MediaTimelinePlayback clock(&timeline);MediaTimelineImageSync sync;Sink sink;
 if(!clock.play()||!sync.update(clock,sink)||sync.active_count()!=1||sink.shows!=1)return 3;
 clock.advance(1000);if(!sync.update(clock,sink)||sync.active_count()!=2||sink.shows!=2)return 4;
 if(!sync.update(clock,sink)||sink.shows!=2)return 5;
 if(!clock.seek(2500)||!sync.update(clock,sink)||sync.active_count()!=0||sink.hides!=2)return 6;
 if(!clock.seek(0)||!sync.update(clock,sink)||sync.active_count()!=1||sink.shows!=3)return 7;
 clock.pause();if(!sync.update(clock,sink)||sync.active_count()!=0||sink.hides!=3)return 8;
 if(!clock.play())return 9;
 sink.fail=true;if(sync.update(clock,sink)||sync.active_count()!=0)return 10;
 sink.fail=false;if(!sync.update(clock,sink)||sync.active_count()!=1)return 11;
 if(!timeline.remove(10)||!timeline.add({10,4,1,MediaClipKind::Image,0,0,2000,{}},assets))return 20;
 if(!sync.update(clock,sink)||sink.visible.at(10).track_id!=4)return 21;
 if(!timeline.remove(10)||!timeline.add({10,4,2,MediaClipKind::Image,0,0,2000,{}},assets))return 22;
 sink.fail=true;
 if(sync.update(clock,sink)||!sink.visible.empty()||sync.active_count())return 23;
 sink.fail=false;
 if(!sync.update(clock,sink)||sink.visible.at(10).asset_id!=2)return 24;
 sync.hide_all(sink);if(sync.active_count()!=0||!sink.visible.empty())return 12;
 // The single-image viewport discards a covered still. Re-present it
 // when the lower-ID clip ends, even if the covered clip never stopped.
 struct Source final:mtb::app::TimelineMediaSource {
  unsigned loads=0;
  bool fail=false;
  bool load_image(std::uint64_t id,mtb::RgbaImage& out)override{
   ++loads;
   if(fail)return false;
   out={1,1,{static_cast<std::uint8_t>(id),0,0,255}};
   return true;
  }
 } source;
 mtb::app::TimelineViewport viewport(&source);
 if(!timeline.remove(10)||!timeline.add({10,1,1,MediaClipKind::Image,0,0,2000,{}},assets))return 30;
 if(!clock.seek(1100)||!sync.update(clock,viewport)||!viewport.showing()||
    viewport.frame().pixels.at(0)!=1)return 31;
 clock.advance(900);
 if(!sync.update(clock,viewport)||!viewport.showing()||viewport.frame().pixels.at(0)!=2)return 32;
 const auto loads=source.loads;
 if(!sync.update(clock,viewport)||source.loads!=loads)return 33;
 if(!clock.seek(1500)||!sync.update(clock,viewport)||viewport.frame().pixels.at(0)!=1)return 34;
 source.fail=true;
 if(!timeline.remove(10)||sync.update(clock,viewport)||viewport.showing())return 35;
 source.fail=false;
 if(!sync.update(clock,viewport)||!viewport.showing()||viewport.frame().pixels.at(0)!=2)return 36;
 sync.hide_all(viewport);
 return 0;
}
