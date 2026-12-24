// Add the recorded sync fixture to the three-shot export through the same
// project API used by Movie Studio. The clip in-points preserve the full WAV.
#ifdef _WIN32
#include "WindowsNext/Source/AppShell/windows_timeline_media_source.hpp"
#endif
#include "WindowsNext/Source/AppShell/timeline_audio.hpp"
#include "WindowsNext/Source/Core/hybrid_project_files.hpp"
#include "WindowsNext/Source/Core/media_timeline_video_sync.hpp"
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace mtb;
using namespace mtb::sim_make;
namespace fs=std::filesystem;
static void require(bool ok,const char* issue){ if(!ok)throw std::runtime_error(issue); }
#ifdef _WIN32
struct Source final : app::WindowsTimelineMediaSource {
 fs::path video;
 fs::path video_path(std::uint64_t id)const override{return id==2?video:fs::path{};}
 bool load_image(std::uint64_t,RgbaImage&)override{return false;}
};
struct Apartment {
 Apartment(){require(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)),"COM startup");}
 ~Apartment(){CoUninitialize();}
};
#endif
static void test(const std::string& hash,bool continuous){
 const fs::path project=fs::absolute("Cinema.mtbx");
 if(!hash.empty()){
  HybridProjectSession base;
  require(load_project_file(project,base),"source project");
  const auto& clips=base.media_timeline().clips();
  require(clips.size()==3 && clips[0].end_ms()==3000 && clips[1].end_ms()==5000 &&
          clips[2].end_ms()==9000 && base.assets().records().size()==2,"unexpected shot layout");
  if(continuous){
   // One movie file already contains the three shots. Do not reopen its
   // decoder at either camera cut in the continuous playback comparison.
   for(unsigned id:{1u,2u,3u})require(base.remove_media_clip(id),"remove split");
   require(base.add_media_clip({1,1,2,MediaClipKind::Video,0,0,9000,{}}),"continuous movie");
  }
  require(base.add_asset({3,base.setup().engine,AssetKind::Audio,"Cut check","Assets/Audio/Cut.wav",
                         hash,AssetState::Imported}),"register WAV");
  require(base.add_media_clip({4,2,3,MediaClipKind::Audio,2500,0,1000,{}}),"first cut");
  require(base.add_media_clip({5,2,3,MediaClipKind::Audio,4500,0,1000,{}}),"second cut");
  require(save_project_file(project,base,0),"save project");
 }
 HybridProjectSession saved;
 require(load_project_file(project,saved),"reopen saved project");
 require(saved.assets().records().size()==3 && saved.media_timeline().clips().size()==(continuous?3:5),"reopen counts");
 for(const auto& a:saved.assets().records())
  require(fs::is_regular_file(fs::absolute(a.relative_source)),"missing asset after relocation");
 auto& clock=saved.media_playback();
 audio::AudioMixer mixer;
 app::TimelineAudio playback(mixer);
 auto sync=[&]{
  require(playback.update(saved.media_timeline(),clock,[](auto,auto&){return false;}),"timeline audio update");
 };
 require(clock.play(),"play");
 int markers[2]={-1,-1};
 auto begin=std::chrono::steady_clock::now();
 for(int ms=0;ms<9000;ms+=10){
  std::this_thread::sleep_until(begin+std::chrono::milliseconds(ms));
  require(clock.position_ms()==static_cast<unsigned>(ms),"clock");
  sync();
  float out[480]{};
  require(mixer.mix(out,480,48000,1),"mix");
  for(int i=0;i<480;++i){
   require(std::isfinite(out[i]),"non-finite PCM");
   if(std::abs(out[i])<=.15f)continue;
   const int index=ms<4000?0:1;
   const int cut=index?5000:3000;
   require(ms>=cut-10 && ms<cut+110,"unexpected signal outside cue");
   if(markers[index]<0)markers[index]=ms*48+i;
  }
  clock.advance(10);
 }
 sync();
 require(!clock.playing()&&!mixer.active_voices()&&!playback.stream_count(),"expected silent end");
 for(int i=0;i<2;++i){
  const int cut=i?5000:3000;
  int offset=markers[i]-cut*48;
  std::cout<<"Cut "<<cut<<" ms, offset "<<offset<<" samples at 48000 Hz\n";
  require(std::abs(offset)<=48,"missing or displaced cue");
 }
#ifdef _WIN32
 Apartment com;
 Source media;
 require(saved.assets().find(2)!=nullptr,"video missing");
 media.video=fs::absolute(saved.assets().find(2)->relative_source);
 app::TimelineViewport viewport(&media);
 MediaTimelineVideoSync picture;
 for(unsigned ms:{0u,3000u,5000u,3000u,0u}){
  require(clock.seek(ms)&&clock.play()&&picture.update(clock,viewport)&&viewport.showing_video(),"Windows decode");
  std::cout<<"Frame "<<ms<<" ms, offset "<<viewport.drift_ms()<<" ms\n";
  require(std::abs(viewport.drift_ms())<=1,"picture timestamp mismatch");
 }
 clock.stop();picture.close_all(viewport);
#endif
 std::cout<<"PASS saved timeline, 3 shots, 2 audio cues, stop and reopen\n";
}
int main(int argc,char** argv){
 try{test(argc==3?argv[2]:"",argc>=2&&std::string(argv[1])=="continuous");return 0;}
 catch(const std::exception& x){std::cerr<<x.what()<<"\n";return 1;}
}
