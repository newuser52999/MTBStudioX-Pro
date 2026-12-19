#include "../Source/Core/audio_mixer.hpp"
#include <array>
#include <limits>
using namespace mtb::audio;
int main(){
 AudioStreamBuffer ring(4,2);
 if(!ring.valid()||ring.capacity_frames()!=4)return 1;
 std::array<float,8> source{{0.25f,-0.25f,0.5f,-0.5f,0.75f,-0.75f,1.5f,-1.5f}};
 if(ring.push(source.data(),4)!=4||ring.available_frames()!=4||ring.free_frames()!=0)return 2;
 if(ring.push(source.data(),1)!=0)return 3;
 AudioMixer mixer;
 auto h=mixer.play_stream(ring,48000,AudioBus::Music,0.5f);
 if(!h.valid()||mixer.active_voices()!=1)return 4;
 std::array<float,8> out{};
 if(!mixer.mix(out.data(),4,48000,2))return 5;
 if(out[0]<0.124f||out[0]>0.126f||out[1]>-0.124f||out[1]<-0.126f)return 6;
 if(mixer.active_voices()!=1||ring.available_frames()!=0)return 7;
 if(ring.underruns()!=0)return 8;
 if(!mixer.mix(out.data(),2,48000,2)||ring.underruns()!=2)return 9;
 if(!mixer.stop(h)||mixer.active_voices()!=0)return 10;
 ring.reset();if(ring.available_frames()!=0||ring.finished())return 11;
 if(ring.push(source.data(),4)!=4)return 12;
 ring.finish();
 auto final=mixer.play_stream(ring,48000);
 if(!final.valid())return 13;
 if(!mixer.mix(out.data(),4,48000,2)||mixer.active_voices()!=0)return 14;
 if(ring.underruns()!=0)return 15;
 AudioStreamBuffer mono(8,1);std::array<float,2> mono_data{{0.4f,0.6f}};
 if(mono.push(mono_data.data(),2)!=2)return 16;
 mono.finish();
 auto mono_voice=mixer.play_stream(mono,24000);
 if(!mono_voice.valid())return 17;
 std::array<float,4> mono_out{};
 if(!mixer.mix(mono_out.data(),4,48000,1)||mono_out[0]<0.39f||mono_out[1]<0.39f||mono_out[2]<0.59f)return 18;
 if(mixer.active_voices()!=0)return 19;
 // Splitting playback into single-frame callbacks must preserve sample order.
 const std::array<float,4> ramp{{0.125f,0.25f,0.375f,0.5f}};
 for(unsigned rate : {48000u,24000u,96000u}){
  AudioStreamBuffer split(4,1);
  if(split.push(ramp.data(),4)!=4)return 20;
  split.finish();
  if(!mixer.play_stream(split,rate).valid())return 21;
  const unsigned frames=4*48000/rate;
  for(unsigned i=0;i<frames;++i){
   float sample=0;
   if(!mixer.mix(&sample,1,48000,1)||sample!=ramp[i*rate/48000])return 22;
   if(mixer.active_voices()!=(i+1<frames?1u:0u))return 23;
  }
  if(split.available_frames()||split.underruns())return 24;
 }
 // A gap must not discard a pending downsampling skip.
 AudioStreamBuffer gap(4,1);
 float sample=0;
 if(gap.push(ramp.data(),1)!=1||!mixer.play_stream(gap,96000).valid())return 25;
 if(!mixer.mix(&sample,1,48000,1)||sample!=ramp[0])return 26;
 if(!mixer.mix(&sample,1,48000,1)||sample!=0||gap.underruns()!=1)return 27;
 if(gap.push(ramp.data()+1,3)!=3)return 28;
 gap.finish();
 if(!mixer.mix(&sample,1,48000,1)||sample!=ramp[2]||mixer.active_voices())return 29;
 // 147 source frames at 44.1 kHz must occupy exactly 160 frames at 48 kHz.
 AudioStreamBuffer music(512,1);
 std::array<float,294> pcm{};
 for(unsigned i=0;i<pcm.size();++i)pcm[i]=float(i)/512;
 if(music.push(pcm.data(),pcm.size())!=pcm.size())return 30;
 music.finish();
 if(!mixer.play_stream(music,44100).valid())return 31;
 std::array<float,320> rendered{};
 if(!mixer.mix(rendered.data(),159,48000,1)||
    !mixer.mix(rendered.data()+159,161,48000,1))return 32;
 for(unsigned i=0;i<rendered.size();++i)
  if(rendered[i]!=pcm[i*147/160])return 33;
 if(mixer.active_voices()||music.underruns())return 34;

 // Halfway through a frame, change output rate without losing the fraction.
 music.reset();
 if(music.push(ramp.data(),2)!=2)return 35;
 music.finish();
 if(!mixer.play_stream(music,24000).valid())return 36;
 if(!mixer.mix(&sample,1,48000,1)||sample!=ramp[0])return 37;
 if(!mixer.mix(rendered.data(),6,96000,1))return 38;
 for(unsigned i=0;i<6;++i)if(rendered[i]!=ramp[(i+2)/4])return 39;
 if(mixer.active_voices())return 40;
 AudioStreamBuffer invalid(4,2);
 const float bad[]={std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity(),0.25f};
 if(invalid.push(bad,2)!=2)return 41;
 float l=1,r=1;
 if(invalid.pop_frame(l,r)!=StreamRead::Frame||l!=0||r!=0)return 42;
 if(invalid.pop_frame(l,r)!=StreamRead::Frame||l!=0||r!=0.25f)return 43;
 return 0;
}
