#include "../Source/Core/media_timeline_audio_sync.hpp"
#include <map>
#include <limits>
struct Sink final:mtb::sim_make::MediaAudioSink{
 std::map<std::uint64_t,mtb::sim_make::MediaAudioCommand> playing;
 unsigned starts=0,seeks=0,stops=0;bool fail_start=false,fail_seek=false;
 bool start(const mtb::sim_make::MediaAudioCommand& c)override{++starts;if(fail_start)return false;playing[c.clip_id]=c;return true;}
 bool seek(std::uint64_t id,std::uint64_t pos)override{++seeks;if(fail_seek)return false;auto i=playing.find(id);if(i==playing.end())return false;i->second.source_position_ms=pos;return true;}
 void stop(std::uint64_t id)noexcept override{++stops;playing.erase(id);}
};
int main(){
 using namespace mtb::sim_make;
 AssetCatalog assets;
 if(!assets.add({1,EngineId::Fighting,AssetKind::Audio,"Music","music.wav","a",AssetState::Imported})||
    !assets.add({2,EngineId::Fighting,AssetKind::Background,"Video","video.mp4","v",AssetState::Imported}))return 1;
 MediaTimeline timeline;
 if(!timeline.add({10,1,1,MediaClipKind::Audio,0,100,4000,{}},assets)||
    !timeline.add({11,2,2,MediaClipKind::Video,0,0,5000,{}},assets)||
    !timeline.add({12,3,1,MediaClipKind::Audio,1000,500,2000,{}},assets))return 2;
 MediaTimelinePlayback clock(&timeline);MediaTimelineAudioSync sync;Sink sink;
 if(!clock.play()||!sync.update(clock,sink)||sink.starts!=1||sink.playing[10].source_position_ms!=100)return 3;
 clock.advance(100);if(!sync.update(clock,sink)||sink.seeks!=0||sink.playing[10].source_position_ms!=100)return 4;
 clock.advance(900);if(!sync.update(clock,sink)||sink.starts!=2||sink.playing[10].source_position_ms!=100||sink.playing[12].source_position_ms!=500)return 5;
 clock.advance(250);if(!sync.update(clock,sink)||sink.seeks!=0)return 6;
 if(!clock.seek(2000)||!sync.update(clock,sink)||sink.seeks!=2||sink.playing[10].source_position_ms!=2100||sink.playing[12].source_position_ms!=1500)return 7;
 clock.pause();if(!sync.update(clock,sink)||sync.active_count()!=0||sink.playing.size()!=0||sink.stops!=2)return 8;
 if(!clock.seek(0)||!clock.play()||!sync.update(clock,sink)||sink.starts!=3)return 9;
 sync.stop_all(sink);if(sync.active_count()!=0||sink.playing.size()!=0)return 10;
 clock.stop();if(!sync.update(clock,sink)||sync.active_count()!=0)return 11;
 // A sink that retains its old voice on failure must also be stopped.
 if(!clock.play()||!sync.update(clock,sink))return 12;
 sink.fail_seek=true;
 if(!clock.seek(50)||sync.update(clock,sink)||!sink.playing.empty()||sync.active_count())return 13;
 sink.fail_seek=false;
 clock.advance(5);
 if(!sync.update(clock,sink)||sink.playing.at(10).source_position_ms!=155)return 14;
 // A replacement clip can reuse the same ID and source time.
 if(!assets.add({3,EngineId::Fighting,AssetKind::Audio,"Other","other.wav","b",AssetState::Imported}))return 20;
 const auto previous_starts=sink.starts,previous_stops=sink.stops;
 if(!timeline.remove(10)||!timeline.add({10,1,3,MediaClipKind::Audio,0,100,4000,{}},assets))return 21;
 if(!sync.update(clock,sink)||sink.playing.at(10).asset_id!=3||
    sink.starts!=previous_starts+1||sink.stops!=previous_stops+1)return 22;
 if(!sync.update(clock,sink)||sink.starts!=previous_starts+1)return 23;
 sync.stop_all(sink);
 // Invalid source-time arithmetic must fail closed without starting a voice.
 MediaTimeline overflow_timeline;
 if(!overflow_timeline.add({90,1,1,MediaClipKind::Audio,0,
    (std::numeric_limits<std::uint64_t>::max)()-5U,10U,{}},assets))return 30;
 MediaTimelinePlayback overflow_clock(&overflow_timeline);
 MediaTimelineAudioSync overflow_sync;Sink overflow_sink;
 if(!overflow_clock.play()||overflow_sync.update(overflow_clock,overflow_sink)||
    overflow_sink.starts!=0U||overflow_sync.active_count()!=0U)return 31;
 return 0;
}
