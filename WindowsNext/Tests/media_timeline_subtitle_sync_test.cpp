#include "../Source/Core/media_timeline_subtitle_sync.hpp"
#include <map>
#include <string>
struct Sink final:mtb::sim_make::MediaSubtitleSink{
 std::map<std::uint64_t,std::string> visible;unsigned shows=0,hides=0;bool fail=false;
 bool show(const mtb::sim_make::MediaSubtitleCue& cue)override{++shows;if(fail)return false;if(!cue.text||cue.text->empty())return false;visible[cue.clip_id]=*cue.text;return true;}
 void hide(std::uint64_t id)noexcept override{++hides;visible.erase(id);}
};
int main(){
 using namespace mtb::sim_make;
 AssetCatalog assets;
 if(!assets.add({1,EngineId::Fighting,AssetKind::Background,"Video","scene.mp4","v",AssetState::Imported}))return 1;
 MediaTimeline timeline;
 if(!timeline.add({10,1,0,MediaClipKind::Subtitle,500,0,2000,"First line"},assets)||
    !timeline.add({11,2,0,MediaClipKind::Subtitle,1000,0,1500,"Second line"},assets)||
    !timeline.add({12,3,1,MediaClipKind::Video,0,0,4000,{}},assets))return 2;
 MediaTimelinePlayback clock(&timeline);MediaTimelineSubtitleSync sync;Sink sink;
 if(!clock.play()||!sync.update(clock,sink)||sync.active_count()!=0)return 3;
 if(!clock.seek(500)||!sync.update(clock,sink)||sink.visible.size()!=1||sink.visible[10]!="First line")return 4;
 if(!sync.update(clock,sink)||sink.shows!=1)return 5;
 clock.advance(500);if(!sync.update(clock,sink)||sink.visible.size()!=2||sink.visible[11]!="Second line")return 6;
 if(!clock.seek(2500)||!sync.update(clock,sink)||!sink.visible.empty()||sink.visible.count(10)!=0||sink.visible.count(11)!=0)return 7;
 clock.pause();if(!sync.update(clock,sink)||!sink.visible.empty()||sink.hides!=2)return 8;
 if(!clock.seek(1000)||!clock.play()||!sync.update(clock,sink)||sink.visible.size()!=2)return 9;
 sync.hide_all(sink);if(sync.active_count()!=0||!sink.visible.empty())return 10;
 sink.fail=true;if(!clock.play()||sync.update(clock,sink)||sync.active_count()!=0)return 11;
 sink.fail=false;if(!sync.update(clock,sink)||sync.active_count()!=2)return 12;
 const auto before=sink.shows;
 if(!timeline.remove(10)||!timeline.add({10,1,0,MediaClipKind::Subtitle,500,0,2000,"Edited"},assets))return 20;
 if(!sync.update(clock,sink)||sink.visible.at(10)!="Edited"||sink.shows!=before+1)return 21;
 if(!timeline.remove(10)||!timeline.add({10,4,0,MediaClipKind::Subtitle,600,0,2000,"Edited"},assets))return 22;
 sink.fail=true;
 if(sync.update(clock,sink)||sink.visible.count(10)||sync.active_count()!=1)return 23;
 sink.fail=false;
 if(!sync.update(clock,sink)||sink.visible.at(10)!="Edited"||sink.shows!=before+3)return 24;
 clock.pause();
 if(!sync.update(clock,sink)||sink.visible.size()!=2)return 25;
 if(!clock.seek(500)||!sync.update(clock,sink)||sink.visible.size()!=1||!sink.visible.count(10))return 26;
 clock.stop();
 if(!sync.update(clock,sink)||!sink.visible.empty())return 27;
 return 0;
}
