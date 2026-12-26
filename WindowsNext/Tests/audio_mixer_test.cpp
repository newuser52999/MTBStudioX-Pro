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
 // Exercise the opt-in spatial path through the real mixer, not a second mixer.
 AudioMixer spatial;
 const auto direction=spatial_stereo({},{1,1e-10,0},{1,0,0},1,0);
 if(!direction||direction->left<=0||direction->mixer_pan!=1)return 30;
 const float point[]={0.5f};
 const AudioClipView mono{point,1,48000,1};
 // The legacy gain/pan conversion loses the quiet channel.
 if(!spatial.play(mono,AudioBus::Effects,direction->mixer_gain,direction->mixer_pan).valid()||
    !spatial.mix(out.data(),1,48000,2)||out[0]!=0)return 31;
 auto sp=spatial.play_spatial(mono,*direction,AudioBus::Effects,true);
 if(!sp.valid()||!spatial.mix(out.data(),1,48000,2)||
    out[0]!=point[0]*direction->left||out[1]!=point[0]*direction->right)return 32;
 if(!spatial.set_bus_gain(AudioBus::Effects,0.5f)||!spatial.set_master_gain(0.5f)||
    !spatial.set_bus_gain(AudioBus::Master,0.5f))return 33;
 if(!spatial.mix(out.data(),1,48000,2)||out[0]!=point[0]*0.125f*direction->left||
    out[1]!=point[0]*0.125f*direction->right)return 34;
 const SpatialStereo changed{0.25f,0.75f,0,0};
 auto invalid=changed;invalid.left=std::numeric_limits<float>::quiet_NaN();
 if(spatial.set_spatial(sp,invalid)||!spatial.set_spatial(sp,changed)||
    !spatial.mix(out.data(),1,48000,1)||out[0]!=0.03125f)return 35;
 if(!spatial.stop(sp)||spatial.set_spatial(sp,changed)||
    spatial.play_spatial({clip.data(),4,48000,2},changed).valid()||
    spatial.play_spatial(mono,invalid).valid())return 36;
 // Slot reuse must restore ordinary balance and reject the stale handle.
 auto ordinary=spatial.play(mono,AudioBus::Effects,1,0,true);
 if(!ordinary.valid()||spatial.set_spatial(sp,changed)||spatial.set_spatial(ordinary,changed)||
    !spatial.mix(out.data(),1,48000,2)||out[0]!=0.0625f||out[1]!=0.0625f||
    !spatial.stop(ordinary))return 37;
 auto owned=std::make_shared<const std::array<float,1>>(std::array<float,1>{0.5f});
 std::weak_ptr<const std::array<float,1>> lifetime=owned;
 if(!spatial.play_spatial({owned->data(),1,48000,1},changed,AudioBus::Effects,false,owned).valid())return 38;
 owned.reset();
 if(lifetime.expired()||!spatial.mix(out.data(),1,48000,2)||!lifetime.expired()||
    out[0]!=0.015625f||out[1]!=0.046875f)return 39;
 for(unsigned i=0;i<64;++i)if(!spatial.play_spatial(mono,changed,AudioBus::Effects,true).valid())return 40;
 if(spatial.play_spatial(mono,changed).valid()||spatial.active_voices()!=64)return 41;
 spatial.stop_all();
 AudioStreamBuffer fresh_stream(2,1);
 if(fresh_stream.push(point,1)!=1)return 42;
 if(!spatial.play_stream(fresh_stream,48000,AudioBus::Effects).valid()||
    !spatial.streams_ready(1)||spatial.streams_ready(2))return 44;
 fresh_stream.finish();
 if(!spatial.streams_ready(2)||
    !spatial.mix(out.data(),1,48000,2)||out[0]!=0.0625f||out[1]!=0.0625f)return 43;
 std::puts("Audio mixer legacy and spatial regression passed");
 return 0;
}
