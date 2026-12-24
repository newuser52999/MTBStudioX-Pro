// Accelerated playback through the production timeline, mixer and WAV streamer.
// The accompanying verifier decodes the entire video to a frame-colour index.
// Windows also checks random access through the actual Media Foundation path.
#ifdef _WIN32
#include "../Source/AppShell/windows_timeline_media_source.hpp"
#endif
#include "../Source/AppShell/timeline_audio.hpp"
#include "../Source/Core/media_timeline_video_sync.hpp"
#include <cmath>
#include <chrono>
#include <thread>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace mtb;
using namespace mtb::sim_make;
namespace fs=std::filesystem;
constexpr unsigned seconds=7*3600, rate=48000, block=rate/100;
void require(bool ok,const char* reason){
 if(!ok)throw std::runtime_error(reason);
}
struct Index final : MediaVideoSink {
 std::string frames;
 std::uint64_t at=0;
 bool open(const MediaVideoCommand& c)override{return seek(c.clip_id,c.source_position_ms);}
 bool seek(std::uint64_t,std::uint64_t ms)override{at=ms;return at/100<frames.size();}
 bool present(std::uint64_t id,std::uint64_t ms)override{return seek(id,ms);}
 void close(std::uint64_t)noexcept override{}
 bool green()const{return frames.at(at/100)=='G';}
};

#ifdef _WIN32
struct Source final : app::WindowsTimelineMediaSource {
 fs::path video_path(std::uint64_t)const override{return fs::absolute("video.mp4");}
 bool load_image(std::uint64_t,RgbaImage&)override{return false;}
};
struct Apartment {
 Apartment(){require(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)),"COM unavailable");}
 ~Apartment(){CoUninitialize();}
};
#endif

void verify(){
 AssetCatalog assets;
 require(assets.add({1,EngineId::Platformer,AssetKind::Audio,"Recording","audio.wav","",AssetState::Imported}),"audio asset");
 require(assets.add({2,EngineId::Platformer,AssetKind::Background,"Picture","video.mp4","",AssetState::Imported}),"video asset");
 MediaTimeline timeline;
 timeline.bind_audio_root(fs::current_path());
 require(timeline.add({1,1,1,MediaClipKind::Audio,0,0,seconds*1000,{}},assets),"audio clip");
 require(timeline.add({2,2,2,MediaClipKind::Video,0,0,seconds*1000,{}},assets),"video clip");
 MediaTimelinePlayback clock(&timeline);
 audio::AudioMixer mixer;
 app::TimelineAudio audio(mixer);
 MediaTimelineVideoSync sync;
 Index index;
 std::ifstream in("frames.txt",std::ios::binary);
 index.frames.assign(std::istreambuf_iterator<char>(in),std::istreambuf_iterator<char>());
 require(index.frames.size()==seconds*10,"incomplete video index");
 auto update=[&]{
  require(audio.update(timeline,clock,[](auto,auto&){return false;}),"streaming playback");
  require(sync.update(clock,index),"video playback");
 };
 auto mix=[&]{
  // Only the accelerated verifier waits. A live device callback must
  // never block, and a missing producer must fail instead of hanging CI.
  if(!mixer.streams_ready(block)){
   const auto limit=std::chrono::steady_clock::now()+std::chrono::seconds(5);
   while(!mixer.streams_ready(block)){
    require(std::chrono::steady_clock::now()<limit,"WAV producer stalled");
    std::this_thread::yield();
   }
  }
  float samples[block]{};
  require(mixer.mix(samples,block,rate,1),"audio mix");
  int first=-1;
  for(unsigned i=0;i<block;++i){
   require(std::isfinite(samples[i]),"invalid mixed sample");
   if(first<0&&std::abs(samples[i])>.15f)first=int(i);
  }
  return first;
 };
 require(clock.play(),"start");
 int low=int(rate),high=-int(rate);
 for(unsigned s=0;s<seconds;++s){
  int onset=-1,flash=-1;
  for(unsigned tick=0;tick<100;++tick){
   update();
   const int local=mix();
   if(local>=0&&onset<0)onset=int(tick*block)+local;
   if(index.green()&&flash<0)flash=int(tick*block);
   require(index.at==clock.position_ms(),"video source lost clock");
   clock.advance(10);
  }
  const int error=onset-flash;
  if(flash!=int(rate/2)||onset<0||std::abs(error)>int(rate/1000)){
   std::cerr<<"Second "<<s<<", audio sample "<<onset<<", flash sample "<<flash<<"\n";
   throw std::runtime_error("A/V marker missing or offset exceeds 1 ms");
  }
  low=std::min(low,error);high=std::max(high,error);
 }
 update();
 require(!clock.playing()&&!mixer.active_voices()&&clock.position_ms()==seconds*1000,"end of timeline");
 unsigned windows_checks=0;
#ifdef _WIN32
 Apartment com;
 Source source;
 app::TimelineViewport viewport(&source);
 MediaTimelineVideoSync native;
#endif
 for(unsigned second:{0u,3600u,7200u,10800u,14400u,18000u,21600u,seconds-1,19u,seconds-2}){
  for(unsigned offset:{400u,500u,700u}){
   const auto ms=second*1000+offset;
   require(clock.seek(ms)&&clock.play(),"seek");
   update();
   clock.pause();update();
   require(mix()<0&&audio.stream_count()==0,"paused stream leaked");
   require(clock.play(),"resume");update();
   require(index.green()==(offset>=500)&&(mix()>=0)==(offset==500),"resume A/V mismatch");
#ifdef _WIN32
   require(native.update(clock,viewport)&&viewport.showing_video(),"Media Foundation seek");
   const auto& frame=viewport.frame();
   require(frame.width==64&&frame.height==64&&frame.pixels.size()==64*64*4,"unexpected picture");
   const auto* px=frame.pixels.data()+(16*64+32)*4;
   const bool ok=index.green()?(px[1]>150&&px[0]<100):(px[0]>150&&px[1]<100);
   require(ok&&std::abs(viewport.drift_ms())<=1,"Media Foundation colour or PTS mismatch");
   ++windows_checks;
#endif
  }
 }
 clock.stop();update();
 std::cout<<"{\"seconds\":"<<seconds<<",\"sample_rate\":"<<rate
  <<",\"min_offset_samples\":"<<low<<",\"max_offset_samples\":"<<high
  <<",\"verified_frames\":"<<index.frames.size()<<",\"markers\":"<<seconds
  <<",\"seek_resume_checks\":30,\"windows_viewport_checks\":"<<windows_checks<<"}\n";
}
}
int main(){
 try{verify();return 0;}
 catch(const std::exception& ex){std::cerr<<ex.what()<<"\n";return 1;}
}
