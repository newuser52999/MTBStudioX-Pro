#include "../Source/Core/media_timeline_av_sync.hpp"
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
 bool open(const MediaVideoCommand& c)override{active[c.clip_id]=c;return true;}
 bool seek(std::uint64_t id,std::uint64_t p)override{auto i=active.find(id);if(i==active.end())return false;i->second.source_position_ms=p;return true;}
 bool present(std::uint64_t id,std::uint64_t p)override{auto i=active.find(id);if(i==active.end())return false;i->second.source_position_ms=p;return true;}
 void close(std::uint64_t id)noexcept override{active.erase(id);}
};
int main(){
 AssetCatalog assets;
 if(!assets.add({1,EngineId::Fighting,AssetKind::Audio,"Music","music.wav","a",AssetState::Imported})||
    !assets.add({2,EngineId::Fighting,AssetKind::Video,"Video","video.mp4","v",AssetState::Imported}))return 1;
 MediaTimeline timeline;
 if(!timeline.add({10,1,1,MediaClipKind::Audio,0,100,5000,{}},assets)||
    !timeline.add({11,2,2,MediaClipKind::Video,0,250,5000,{}},assets))return 2;
 MediaTimelinePlayback clock(&timeline);MediaTimelineAvSync sync;Audio audio;Video video;
 if(!clock.play())return 3;
 auto result=sync.update(clock,audio,video);
 if(!result.ok()||sync.active_audio_count()!=1U||sync.active_video_count()!=1U||
    audio.active.at(10).source_position_ms!=100U||video.active.at(11).source_position_ms!=250U)return 4;
 // Audio keeps playing by itself between seeks, so it is not told its position again.
 clock.advance(250);
 result=sync.update(clock,audio,video);
 if(!result.ok()||audio.active.at(10).source_position_ms!=100U||
    video.active.at(11).source_position_ms!=500U)return 5;
 if(!clock.seek(1000))return 6;
 result=sync.update(clock,audio,video);
 if(!result.ok()||audio.active.at(10).source_position_ms!=1100U||
    video.active.at(11).source_position_ms!=1250U)return 7;
 sync.stop(audio,video);
 if(sync.active_audio_count()||sync.active_video_count()||!audio.active.empty()||!video.active.empty())return 8;
 clock.stop();result=sync.update(clock,audio,video);
 if(!result.ok()||sync.active_audio_count()||sync.active_video_count())return 9;
 return 0;
}