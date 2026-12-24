#pragma once
#include "../Source/AppShell/timeline_audio.hpp"
#include "../Source/AppShell/timeline_viewport.hpp"
#include <chrono>
#include <fstream>

// The Windows color fixture switches to green at 500 ms. Put a single
// positive impulse at the same time, and a negative one at 125 ms.
template<class CheckFrame>
bool check_timeline_av(mtb::app::TimelineViewport& viewport,CheckFrame check_frame){
 using namespace mtb;
 using namespace sim_make;
 namespace fs=std::filesystem;
 const auto root=fs::temp_directory_path()/("mtb-av-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
 if(!fs::create_directory(root))return false;
 const auto file=root/"pulses.wav";
 struct Cleanup {
  fs::path file;
  ~Cleanup(){std::error_code ec;fs::remove(file,ec);fs::remove(file.parent_path(),ec);}
 } cleanup{file};
 {
  std::ofstream out(file,std::ios::binary);
  auto le=[&](unsigned v,int n=4){for(int i=0;i<n;++i)out.put(static_cast<char>(v>>(8*i)));};
  out<<"RIFF";le(96036);out<<"WAVEfmt ";le(16);le(1,2);le(1,2);
  le(48000);le(96000);le(2,2);le(16,2);out<<"data";le(96000);
  for(unsigned i=0;i<48000;++i)le(i==24000?16384:i==6000?49152:0,2);
  out.close();if(!out)return false;
 }
 AssetCatalog assets;
 MediaTimeline tl;
 tl.bind_audio_root(root);
 if(!assets.add({1,EngineId::Fighting,AssetKind::Background,"Colors","colors.mp4","",AssetState::Imported})||
    !assets.add({2,EngineId::Fighting,AssetKind::Audio,"Pulses","pulses.wav","",AssetState::Imported})||
    !tl.add({1,1,1,MediaClipKind::Video,0,0,1000,{}},assets)||
    !tl.add({2,2,2,MediaClipKind::Audio,0,0,1000,{}},assets))return false;
 MediaTimelinePlayback clock(&tl);
 MediaTimelineVideoSync video;
 audio::AudioMixer mixer;
 app::TimelineAudio sound(mixer);
 auto update=[&]{
  return sound.update(tl,clock,[](auto,auto&){return false;})&&video.update(clock,viewport);
 };
 auto sample=[&](float expected){
  float value=0;return mixer.mix(&value,1,48000,1)&&value==expected;
 };
 if(!clock.play()||!update()||!sample(0)||!check_frame(0))return false;
 // Simulate a blocked render loop. No explicit seek should be required.
 clock.advance(500);
 if(!update()||!sample(0.5f)||!check_frame(500))return false;
 clock.pause();
 if(!update()||!check_frame(500)||!sample(0)||mixer.active_voices())return false;
 if(!clock.seek(125)||!update()||!check_frame(125)||!sample(0))return false;
 if(!clock.play()||!update()||!sample(-0.5f)||!check_frame(125))return false;
 if(!clock.seek(499)||!update()||!check_frame(499))return false;
 float last[48]{};
 if(!mixer.mix(last,48,48000,1))return false;
 for(auto x:last)if(x!=0)return false;
 clock.advance(1);
 if(!update()||!check_frame(500)||!sample(0.5f))return false;
 clock.stop();
 return update()&&!viewport.showing()&&!sound.stream_count()&&!mixer.active_voices();
}
