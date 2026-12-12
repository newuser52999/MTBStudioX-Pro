#include "../Source/Core/media_timeline_video_sync.hpp"
#include <map>
struct Sink final:mtb::sim_make::MediaVideoSink{
 std::map<std::uint64_t,mtb::sim_make::MediaVideoCommand> opened;
 unsigned opens=0,seeks=0,presents=0,closes=0;bool fail_open=false;
 bool open(const mtb::sim_make::MediaVideoCommand& c)override{++opens;if(fail_open)return false;opened[c.clip_id]=c;return true;}
 bool seek(std::uint64_t id,std::uint64_t pos)override{++seeks;auto i=opened.find(id);if(i==opened.end())return false;i->second.source_position_ms=pos;return true;}
 bool present(std::uint64_t id,std::uint64_t pos)override{++presents;auto i=opened.find(id);if(i==opened.end())return false;i->second.source_position_ms=pos;return true;}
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
 return 0;
}
