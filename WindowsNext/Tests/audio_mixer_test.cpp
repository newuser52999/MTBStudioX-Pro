#include "../Source/Core/audio_mixer.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
using namespace mtb::audio;
int main(){
 std::array<float,8> clip{{1,0.5f,0.5f,0.25f,0,-0.5f,-0.5f,-0.25f}};
 AudioMixer mixer;auto h=mixer.play({clip.data(),4,48000,2},AudioBus::Effects,0.5f,0,false);
 if(!h.valid()||mixer.active_voices()!=1)return 1;
 std::array<float,16> out{};if(!mixer.mix(out.data(),4,48000,2))return 2;
 if(out[0]<0.49f||out[0]>0.51f||out[1]<0.24f||out[1]>0.26f)return 3;
 if(mixer.active_voices()!=0)return 4;
 if(mixer.stop(h))return 5;
 if(!mixer.set_bus_gain(AudioBus::Music,0.25f)||mixer.set_bus_gain(AudioBus::Count,1))return 6;
 auto loop=mixer.play({clip.data(),4,48000,2},AudioBus::Music,1,0,true);
 if(!loop.valid())return 7;
 if(!mixer.mix(out.data(),8,48000,2)||mixer.active_voices()!=1)return 8;
 if(!mixer.stop(loop)||mixer.active_voices()!=0)return 9;
 if(mixer.play({nullptr,0,48000,2}).valid())return 10;
 auto seeked=mixer.play_from({clip.data(),4,48000,2},2,AudioBus::Music,1,0,false);
 if(!seeked.valid()||mixer.active_voices()!=1)return 12;
 if(!mixer.mix(out.data(),1,48000,2)||std::fabs(out[0])>0.00001f||std::fabs(out[1]+0.125f)>0.00001f){std::fprintf(stderr,"seeked mix: left=%f right=%f\\n",out[0],out[1]);return 13;}
 if(mixer.active_voices()!=1||!mixer.stop(seeked))return 14;
 if(mixer.play_from({clip.data(),4,48000,2},4).valid())return 15;
 if(!mixer.set_master_gain(0.5f)||mixer.set_master_gain(2.0f))return 11;
 mixer.stop_all();

 AudioMixer clips;
 const float pair[]={0.0f,1.0f};
 auto repeat=clips.play({pair,2,24000,1},AudioBus::Effects,1,0,true);
 if(!repeat.valid()||!clips.mix(out.data(),5,48000,1))return 16;
 // Interpolate across the loop seam just like any adjacent samples.
 if(out[0]!=0||out[1]!=0.5f||out[2]!=1||out[3]!=0.5f||out[4]!=0)return 17;
 if(!clips.stop(repeat))return 18;
 // Switching output rates must preserve the current fractional clip position.
 auto rate_change=clips.play({pair,2,24000,1},AudioBus::Effects,1,0,true);
 if(!rate_change.valid()||!clips.mix(out.data(),1,48000,1)||out[0]!=0.0f)return 28;
 if(!clips.mix(out.data(),4,96000,1)||out[0]!=0.5f||out[1]!=0.75f||
    out[2]!=1.0f||out[3]!=0.75f||!clips.stop(rate_change))return 29;


 // A single 8 kHz frame lasts exactly six output frames at 48 kHz.
 if(!clips.play({pair+1,1,8000,1}).valid())return 19;
 if(!clips.mix(out.data(),5,48000,1)||clips.active_voices()!=1)return 20;
 if(!clips.mix(out.data(),2,48000,1)||out[0]!=1||out[1]!=0||clips.active_voices())return 21;
 // A clip and a stream must pass through the same bus gains exactly once.
 if(!clips.set_master_gain(0.5f)||!clips.set_bus_gain(AudioBus::Master,0.25f)||
    !clips.set_bus_gain(AudioBus::Music,0.5f))return 22;
 for(auto bus:{AudioBus::Music,AudioBus::Master}){
  const float expected=bus==AudioBus::Master?0.125f:0.0625f;
  if(!clips.play({pair+1,1,48000,1},bus).valid()||
     !clips.mix(out.data(),1,48000,1)||out[0]!=expected)return 23;
  AudioStreamBuffer stream(2,1);
  if(stream.push(pair+1,1)!=1)return 24;
  stream.finish();
  if(!clips.play_stream(stream,48000,bus).valid()||
     !clips.mix(out.data(),1,48000,1)||out[0]!=expected||clips.active_voices())return 25;
 }
 AudioMixer safe;
 const float bad[]={std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity(),0.25f};
 const float good[]={0.25f,0.25f,0.25f,0.25f};
 if(!safe.play({bad,4,48000,1}).valid()||!safe.play({good,4,48000,1}).valid())return 26;
 if(!safe.mix(out.data(),4,48000,1)||out[0]!=0.25f||out[1]!=0.25f||out[2]!=0.25f||out[3]!=0.5f)return 27;
 return 0;
}
