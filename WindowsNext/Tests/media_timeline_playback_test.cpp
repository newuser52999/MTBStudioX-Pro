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
 clock.bind(nullptr);if(clock.play()||!clock.active_clips().empty())return 13;
 return 0;
}
