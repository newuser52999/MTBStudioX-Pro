#include "../Source/Core/media_timeline_playback.hpp"
int main(){
 using namespace mtb::sim_make;
 AssetCatalog assets;
 if(!assets.add({1,EngineId::Fighting,AssetKind::Background,"Video","Media/scene.mp4","v",AssetState::Imported})||
    !assets.add({2,EngineId::Fighting,AssetKind::Audio,"Music","Media/music.wav","a",AssetState::Imported}))return 1;
 MediaTimeline timeline;
 if(!timeline.add({10,1,1,MediaClipKind::Video,0,100,5000,{}},assets)||
    !timeline.add({11,2,2,MediaClipKind::Audio,500,0,4500,{}},assets)||
    !timeline.add({12,3,0,MediaClipKind::Subtitle,1000,0,2000,"Hello"},assets))return 2;
 MediaTimelinePlayback clock(&timeline);
 if(!clock.play()||clock.duration_ms()!=5000||clock.position_ms()!=0)return 3;
 if(!clock.seek(500)||!clock.play())return 4;
 auto active=clock.active_clips();
 if(active.size()!=2||active[0]->id!=10||active[1]->id!=11)return 5;
 clock.advance(500);
 active=clock.active_clips();
 if(clock.position_ms()!=1000||active.size()!=3||active[2]->id!=12)return 6;
 clock.pause();clock.advance(1000);
 if(clock.position_ms()!=1000||clock.playing())return 7;
 if(!clock.play()||!clock.seek(3000)||clock.position_ms()!=3000)return 8;
 active=clock.active_clips();
 if(active.size()!=2||active[0]->id!=10||active[1]->id!=11)return 9;
 clock.advance(5000);
 if(clock.position_ms()!=5000||clock.playing()||!clock.active_clips().empty())return 10;
 if(clock.seek(5001)||clock.position_ms()!=5000)return 11;
 clock.stop();if(clock.position_ms()!=0||clock.playing())return 12;
 if(!clock.play()||!clock.seek(5000)||clock.playing()||clock.previewing())return 30;
 if(!clock.seek(0)||!clock.previewing()||clock.playing())return 31;
 clock.bind(nullptr);if(clock.play()||!clock.active_clips().empty())return 13;
 ProjectTimeline source;
 source.clips=timeline;
 if(!source.clock.play()||!source.clock.seek(4000))return 14;
 const auto revision=source.clock.seek_revision();
 auto valid=[&](const ProjectTimeline& t){
  return t.clock.timeline()==&t.clips&&t.clock.playing()&&t.clock.position_ms()==4000&&
         t.clock.seek_revision()==revision&&t.clock.active_clips().size()==2;
 };
 ProjectTimeline copy(source),assigned;
 assigned=source;
 if(!valid(copy)||!valid(assigned))return 15;
 ProjectTimeline moved(std::move(copy)),destination;
 destination=std::move(assigned);
 if(!valid(moved)||!valid(destination)||copy.clock.playing()||assigned.clock.playing())return 16;
 if(!destination.clips.remove(10)||!destination.clips.remove(11))return 17;
 destination.clock.advance(1);
 if(destination.clock.playing()||destination.clock.position_ms()!=3000||!valid(source))return 18;
 return 0;
}
