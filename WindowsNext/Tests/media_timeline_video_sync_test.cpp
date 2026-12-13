#include "../Source/Core/media_timeline_video_sync.hpp"
#include <map>
struct Sink final:mtb::sim_make::MediaVideoSink{
 std::map<std::uint64_t,mtb::sim_make::MediaVideoCommand> opened;
 std::uint64_t fail_present_id=0;
 unsigned opens=0,seeks=0,presents=0,closes=0;bool fail_open=false,fail_seek=false;
 bool open(const mtb::sim_make::MediaVideoCommand& c)override{++opens;if(fail_open)return false;opened[c.clip_id]=c;return true;}
 bool seek(std::uint64_t id,std::uint64_t pos)override{++seeks;if(fail_seek)return false;auto i=opened.find(id);if(i==opened.end())return false;i->second.source_position_ms=pos;return true;}
 bool present(std::uint64_t id,std::uint64_t pos)override{++presents;if(id==fail_present_id)return false;auto i=opened.find(id);if(i==opened.end())return false;i->second.source_position_ms=pos;return true;}
 void close(std::uint64_t id)noexcept override{++closes;opened.erase(id);}
};
int main(){
 using namespace mtb::sim_make;
 AssetCatalog assets;
 if(!assets.add({1,EngineId::Fighting,AssetKind::Background,"Scene","scene.mp4","v",AssetState::Imported})||
    !assets.add({2,EngineId::Fighting,AssetKind::Background,"Cutscene","cut.mp4","c",AssetState::Imported})||
    !assets.add({3,EngineId::Fighting,AssetKind::Audio,"Music","music.wav","a",AssetState::Imported}))return 1;
 MediaTimeline timeline;
 if(!timeline.add({10,1,1,MediaClipKind::Video,0,250,4000,{}},assets)||
    !timeline.add({11,2,2,MediaClipKind::Video,1000,500,2000,{}},assets)||
    !timeline.add({12,3,3,MediaClipKind::Audio,0,0,4000,{}},assets))return 2;
 MediaTimelinePlayback clock(&timeline);MediaTimelineVideoSync sync;Sink sink;
 if(!clock.play()||!sync.update(clock,sink)||sink.opens!=1||sink.presents!=1||sink.opened[10].source_position_ms!=250)return 3;
 clock.advance(100);if(!sync.update(clock,sink)||sink.seeks||sink.presents!=2||sink.opened[10].source_position_ms!=350)return 4;
 clock.advance(900);if(!sync.update(clock,sink)||sink.opens!=2||sink.opened[10].source_position_ms!=1250||sink.opened[11].source_position_ms!=500)return 5;
 if(!clock.seek(2000)||!sync.update(clock,sink)||sink.seeks!=2||sink.opened[10].source_position_ms!=2250||sink.opened[11].source_position_ms!=1500)return 6;
 clock.pause();if(!sync.update(clock,sink)||sync.active_count()!=0||sink.opened.size()!=0||sink.closes!=2)return 7;
 if(!clock.seek(0)||!clock.play())return 8;
 sink.fail_open=true;if(sync.update(clock,sink)||sync.active_count()!=0)return 9;
 sink.fail_open=false;if(!sync.update(clock,sink)||sync.active_count()!=1||sink.opens!=4)return 10;
 sync.close_all(sink);if(sync.active_count()!=0||!sink.opened.empty())return 11;
 if(!sync.update(clock,sink))return 12;
 sink.fail_seek=true;
 const auto presented=sink.presents;
 if(!clock.seek(100)||sync.update(clock,sink)||sink.presents!=presented)return 13;
 if(!sink.opened.empty()||sync.active_count()!=0||sink.closes!=4)return 14;
 sink.fail_seek=false;
 clock.advance(5);
 if(!sync.update(clock,sink)||sink.opened.at(10).source_position_ms!=355)return 15;
 // A replacement clip can reuse the same ID and source time.
 const auto previous_starts=sink.opens,previous_stops=sink.closes;
 if(!timeline.remove(10)||!timeline.add({10,1,2,MediaClipKind::Video,0,250,4000,{}},assets))return 21;
 if(!sync.update(clock,sink)||sink.opened.at(10).asset_id!=2||
    sink.opens!=previous_starts+1||sink.closes!=previous_stops+1)return 22;
 if(!sync.update(clock,sink)||sink.opens!=previous_starts+1)return 23;
 // A broken decoder must not interrupt another clip on the same asset.
 if(!clock.seek(1100)||!sync.update(clock,sink)||sync.active_count()!=2)return 24;
 const auto opens_before=sink.opens,closes_before=sink.closes;
 sink.fail_present_id=10;
 clock.advance(10);
 if(sync.update(clock,sink)||sync.active_count()!=1||sink.opened.count(10)||
    sink.closes!=closes_before+1||sink.opened.at(11).source_position_ms!=610)return 25;
 // Failure on the first frame after reopening must also release the decoder.
 clock.advance(10);
 if(sync.update(clock,sink)||sync.active_count()!=1||sink.opens!=opens_before+1||
    sink.closes!=closes_before+2||sink.opened.at(11).source_position_ms!=620)return 26;
 sink.fail_present_id=0;
 clock.advance(10);
 if(!sync.update(clock,sink)||sync.active_count()!=2||sink.opens!=opens_before+2||
    sink.opened.at(10).source_position_ms!=1380||sink.opened.at(11).source_position_ms!=630)return 27;
 sync.close_all(sink);
 return 0;
}
