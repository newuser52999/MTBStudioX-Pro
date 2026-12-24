#ifdef _WIN32
#include "timeline_av_check.hpp"
#include "../Source/Core/windows_timeline_video_sink.hpp"
#include "../Source/Core/windows_video_preview.hpp"
#include "../Source/AppShell/windows_timeline_media_source.hpp"
#include <chrono>
#include <iostream>
static int native_preview_test(){
 using namespace mtb;
 using media::video_detail::rgb32_pitch;
 if(rgb32_pitch(64,64,64,16384)!=256||rgb32_pitch(64,64,-64,16384)!=256||
    rgb32_pitch(64,64,272,17408)!=272||rgb32_pitch(64,64,-256,16384)!=256)return 120;
 if(rgb32_pitch(64,64,64,16383)||rgb32_pitch(64,64,64,16385)||
    rgb32_pitch(64,64,128,16384)||rgb32_pitch(64,64,256,16383)||
    rgb32_pitch(64,64,0,16384)||rgb32_pitch(64,0,256,16384))return 121;
 const auto file=std::filesystem::path(__FILE__).parent_path()/"fixtures"/"timeline_colors.mp4";
 media::VideoMetadata info;
 if(!media::probe_timeline_video(file,info)||info.width!=64||info.height!=64||info.duration_ms!=1000)return 74;
 if(media::probe_timeline_video(file.parent_path()/"missing.mp4",info)||info.duration_ms!=1000)return 75;
 RgbaImage image;
 media::WindowsTimelineVideoSink video(
  [&](std::uint64_t asset){return asset==1?file:std::filesystem::path{};},
  [&](std::uint64_t clip,const RgbaImage* frame){
   if(clip!=10)return false;
   image=frame?*frame:RgbaImage{};
   return true;
  });
 if(video.open({10,2,0})||!video.open({10,1,0}))return 51;
 auto color=[&](unsigned row,unsigned channel){
  if(image.width!=64||image.height!=64||image.pixels.size()!=64*64*4)return false;
  const auto* p=image.pixels.data()+(row*64+32)*4;
  return p[channel]>180&&p[(channel+1)%3]<65&&p[(channel+2)%3]<65&&p[3]==255;
 };
 if(!video.present(10,0)||!color(8,0)||!color(56,2))return 52;
 if(!video.present(10,499)||!color(8,0))return 53;
 if(!video.present(10,500)||!color(8,1)||!color(56,1))return 54;
 if(!video.seek(10,100)||!video.present(10,100)||!color(8,0))return 55;
 if(!video.present(10,999)||!color(8,1)||video.present(10,1000)||video.seek(10,1000))return 76;
 video.close(10);
 if(!image.pixels.empty()||video.present(10,0))return 56;
 if(!video.open({10,1,750})||!video.present(10,750)||!color(8,1))return 57;
 video.close(10);
 // Exercise the same viewport interface used by the Windows app.
 struct Source final:app::WindowsTimelineMediaSource {
  std::filesystem::path local;
  std::filesystem::path video_path(std::uint64_t id)const override{
   return id==1?local:std::filesystem::path{};
  }
  bool load_image(std::uint64_t,RgbaImage&)override{return false;}
 } source;
 source.local=file;
 app::TimelineViewport viewport(&source);
 if(viewport.open({5,2,0})||!viewport.open({5,1,0})||!viewport.open({6,1,0}))return 67;
 if(!viewport.present(5,735)||!viewport.showing_video()||viewport.drift_ms()!=35)return 68;
 image=viewport.frame();
 if(!color(8,1))return 69;
 // Three timer ticks can land in one 100 ms frame. Keep the uploaded
 // picture but update its drift, then advance exactly at the next sample.
 const auto first_revision=viewport.revision();
 if(!viewport.present(5,768)||viewport.drift_ms()!=68||viewport.revision()!=first_revision)return 125;
 if(!viewport.present(5,799)||viewport.drift_ms()!=99||viewport.revision()!=first_revision)return 126;
 if(!viewport.present(5,800)||viewport.drift_ms()!=0||viewport.revision()==first_revision)return 127;
 if(!viewport.present(6,125)||!viewport.present(5,825)||viewport.drift_ms()!=25)return 70;
 viewport.close(5);
 if(!viewport.seek(6,100)||!viewport.present(6,125)||viewport.drift_ms()!=25)return 71;
 image=viewport.frame();
 if(!color(8,0)||!color(56,2))return 72;
 // A seek between frames must preserve the frame's timestamp and color.
 if(!viewport.seek(6,735)||!viewport.present(6,735)||viewport.drift_ms()!=35)return 122;
 if(!viewport.seek(6,499)||!viewport.present(6,499)||viewport.drift_ms()!=99)return 123;
 image=viewport.frame();
 if(!color(8,0)||!color(56,2))return 124;
 if(!viewport.present(6,500)||viewport.drift_ms()!=0)return 128;
 image=viewport.frame();
 if(!color(8,1))return 129;
 if(!viewport.present(6,900)||!viewport.present(6,999)||viewport.present(6,1000))return 130;
 viewport.clear();
 if(viewport.showing()||source.seek_video(1,50))return 73;
 if(!check_timeline_av(viewport,[&](unsigned ms){
  image=viewport.frame();
  return viewport.showing_video()&&viewport.drift_ms()==ms%100&&color(8,ms>=500?1:0);
 }))return 77;
 // The UI may issue a burst of seeks while a previous decode is in flight.
 media::WindowsVideoPreview worker;
 media::WindowsVideoPreview::Result result;
 const auto wait_frame=[&]{
  const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(10);
  while(std::chrono::steady_clock::now()<limit){
   if(worker.take(result))return true;
   std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  return false;
 };
 if(worker.request("relative.mp4",10,0,0))return 58;
 for(unsigned i=0;i<100;++i)if(!worker.request(file,10,i,0))return 59;
 if(!worker.request(file,10,700,1)||!wait_frame()||!result.ok||
    result.source_ms!=700||result.clip_id!=10)return 60;
 image=std::move(result.frame);
 if(!color(8,1))return 61;
 if(!worker.request(file,10,800,1))return 62;
 worker.reset();
 if(worker.take(result))return 63;
 if(!worker.request(file.parent_path()/"missing.mp4",11,0,2)||
    !wait_frame()||result.ok||result.clip_id!=11)return 64;
 if(!worker.request(file,12,100,3)||!wait_frame()||!result.ok||result.clip_id!=12)return 65;
 image=std::move(result.frame);
 if(!color(8,0)||!color(56,2))return 66;
 return 0;
}
#endif
#include "../Source/Core/media_timeline_video_sync.hpp"
#include <map>
struct Sink final:mtb::sim_make::MediaVideoSink{
 std::map<std::uint64_t,mtb::sim_make::MediaVideoCommand> opened;
 std::uint64_t fail_present_id=0;
 unsigned opens=0,seeks=0,presents=0,closes=0;bool fail_open=false,fail_seek=false,paused_preview=false;
 bool supports_paused_preview()const override{return paused_preview;}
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
 // A three-shot movie with non-zero source trim stays continuous at both
 // splits. Rewinds, gaps, overlaps and unrelated sources must reset it.
 {
  MediaTimeline film;
  if(!film.add({1,1,1,MediaClipKind::Video,0,250,9000,{}},assets)||
     !film.split(1,3000,2,assets)||!film.split(2,5000,3,assets))return 130;
  const auto& a=*film.find(1);
  const auto& b=*film.find(2);
  const auto& c=*film.find(3);
  if(!continues_video_source(a,b)||!continues_video_source(b,c)||
     continues_video_source(b,a)||continues_video_source(a,c))return 131;
  auto changed=b;
  changed.source_in_ms=0;if(continues_video_source(a,changed))return 132;
  changed=b;++changed.start_ms;if(continues_video_source(a,changed))return 133;
  changed=b;--changed.start_ms;if(continues_video_source(a,changed))return 134;
  changed=b;changed.asset_id=2;if(continues_video_source(a,changed))return 135;
  changed=b;changed.track_id=2;if(continues_video_source(a,changed))return 136;
  changed=b;changed.kind=MediaClipKind::Audio;if(continues_video_source(a,changed))return 137;
 }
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
 // The Windows sink supports paused preview, so a positioned paused playhead
 // can still show the selected frame without starting audio playback.
 if(!clock.seek(2000))return 28;
 sink.paused_preview=true;
 if(!sync.update(clock,sink)||sync.active_count()!=2||sink.opened.size()!=2)return 29;
 clock.pause();
 if(!sync.update(clock,sink)||sync.active_count()!=2)return 30;
 sync.close_all(sink);
 sink.paused_preview=false;
#ifdef _WIN32
 if(FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED)))return 49;
 if(FAILED(MFStartup(MF_VERSION))){CoUninitialize();return 50;}
 const auto native_result=native_preview_test();
 MFShutdown();
 CoUninitialize();
 if(native_result){std::cerr<<"Native video check failed "<<native_result<<'\n';return native_result;}
#endif
 return 0;
}
