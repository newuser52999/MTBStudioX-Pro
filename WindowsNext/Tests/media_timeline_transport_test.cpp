#include "../Source/Core/media_timeline_transport.hpp"
#include <map>
using namespace mtb::sim_make;
struct Audio final:MediaAudioSink{
 std::map<std::uint64_t,MediaAudioCommand> active;
 bool start(const MediaAudioCommand& c)override{active[c.clip_id]=c;return true;}
 bool seek(std::uint64_t id,std::uint64_t p)override{auto i=active.find(id);if(i==active.end())return false;i->second.source_position_ms=p;return true;}
 void stop(std::uint64_t id)noexcept override{active.erase(id);}
};
struct Video final:MediaVideoSink{
 std::map<std::uint64_t,MediaVideoCommand> active;
 bool supports_paused_preview()const override{return true;}
 bool open(const MediaVideoCommand& c)override{active[c.clip_id]=c;return true;}
 bool seek(std::uint64_t id,std::uint64_t p)override{auto i=active.find(id);if(i==active.end())return false;i->second.source_position_ms=p;return true;}
 bool present(std::uint64_t id,std::uint64_t p)override{auto i=active.find(id);if(i==active.end())return false;i->second.source_position_ms=p;return true;}
 void close(std::uint64_t id)noexcept override{active.erase(id);}
};
int main(){
 AssetCatalog assets;
 if(!assets.add({1,EngineId::Fighting,AssetKind::Audio,"Music","music.wav","a",AssetState::Imported})||
    !assets.add({2,EngineId::Fighting,AssetKind::Background,"Video","video.mp4","v",AssetState::Imported}))return 1;
 MediaTimeline timeline;
 if(!timeline.add({10,1,1,MediaClipKind::Audio,0,100,5000,{}},assets)||
    !timeline.add({11,2,2,MediaClipKind::Video,0,250,5000,{}},assets))return 2;
 MediaTimelinePlayback clock(&timeline);MediaTimelineAvSync av;Audio audio;Video video;
 MediaTimelineTransport transport(clock,av,audio,video);
 auto state=transport.snapshot();if(state.position_ms||state.duration_ms!=5250U||state.playing)return 3;
 if(!transport.play())return 4;
 auto result=transport.tick(250U);
 state=transport.snapshot();
 if(!result.ok()||state.position_ms!=250U||!state.playing||
    audio.active.at(10).source_position_ms!=350U||video.active.at(11).source_position_ms!=500U)return 5;
 if(!transport.seek(1000U))return 6;
 state=transport.snapshot();
 if(state.position_ms!=1000U||audio.active.at(10).source_position_ms!=1100U||
    video.active.at(11).source_position_ms!=1250U)return 7;
 transport.pause();state=transport.snapshot();
 if(state.playing||av.active_audio_count()!=0U||av.active_video_count()!=1U)return 8;
 if(!transport.seek(2000U)||video.active.at(11).source_position_ms!=2250U)return 9;
 transport.stop();state=transport.snapshot();
 if(state.position_ms||state.playing||av.active_audio_count()||av.active_video_count()||
    !audio.active.empty()||!video.active.empty())return 10;
 if(transport.seek(6000U))return 11;
 return 0;
}