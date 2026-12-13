#pragma once
#include "audio_stream_buffer.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

namespace mtb::audio {
enum class AudioBus : std::uint8_t { Master, Music, Effects, Voice, Ambience, UI, Count };
struct AudioClipView {
 const float* samples=nullptr; // interleaved normalized float PCM
 std::size_t frames=0;
 unsigned sample_rate=48000;
 unsigned channels=2;
 bool valid()const{return samples&&frames>0&&sample_rate>=8000&&sample_rate<=192000&&(channels==1||channels==2)&&frames<=(std::numeric_limits<std::size_t>::max)()/channels;}
};
struct AudioVoiceHandle {std::uint16_t slot=0xffff;std::uint32_t generation=0;bool valid()const{return slot!=0xffff&&generation!=0;}};
class AudioMixer {
 static constexpr std::size_t voice_capacity=64;
 struct Voice {
  AudioClipView clip{};
  AudioStreamBuffer* stream=nullptr;
  unsigned stream_rate=48000;
  // One source frame costs stream_output_rate ticks. Integer addition
  // keeps exact rate boundaries across arbitrarily sized callbacks.
  std::uint64_t stream_phase=0;
  unsigned stream_output_rate=0;
  float stream_left=0,stream_right=0;
  bool stream_has_frame=false;
  double position=0;
  float gain=1,pan=0;
  AudioBus bus=AudioBus::Effects;
  std::uint32_t generation=1;
  bool active=false,loop=false;
 };
 std::array<Voice,voice_capacity> voices_{};
 std::array<float,static_cast<std::size_t>(AudioBus::Count)> bus_gain_{{1,1,1,1,1,1}};
 float master_gain_=1;
 static constexpr std::size_t bus_index(AudioBus b){return static_cast<std::size_t>(b);}
 static float sample(const Voice& v,std::size_t frame,unsigned channel){
  const unsigned src_channel=v.clip.channels==1?0:channel;
  return v.clip.samples[frame*v.clip.channels+src_channel];
 }
public:
 AudioVoiceHandle play_from(AudioClipView clip,std::size_t start_frame,AudioBus bus=AudioBus::Effects,float gain=1.0f,float pan=0.0f,bool loop=false){
  if(!clip.valid()||start_frame>=clip.frames||bus_index(bus)>=bus_gain_.size()||!std::isfinite(gain)||gain<0||gain>4||!std::isfinite(pan)||pan< -1||pan>1)return {};
  for(std::size_t i=0;i<voices_.size();++i)if(!voices_[i].active){
   auto& v=voices_[i];v.clip=clip;v.stream=nullptr;v.position=static_cast<double>(start_frame);v.gain=gain;v.pan=pan;v.bus=bus;v.loop=loop;v.active=true;
   if(++v.generation==0)++v.generation;
   return {static_cast<std::uint16_t>(i),v.generation};
  }
  return {};
 }
 AudioVoiceHandle play(AudioClipView clip,AudioBus bus=AudioBus::Effects,float gain=1.0f,float pan=0.0f,bool loop=false){
  return play_from(clip,0,bus,gain,pan,loop);
 }
 bool stop(AudioVoiceHandle h){
  if(!h.valid()||h.slot>=voices_.size())return false;
  auto& v=voices_[h.slot];if(!v.active||v.generation!=h.generation)return false;
  v.active=false;v.clip={};v.stream=nullptr;return true;
 }
 bool set_master_gain(float gain){if(!std::isfinite(gain)||gain<0||gain>1)return false;master_gain_=gain;return true;}
 bool set_bus_gain(AudioBus bus,float gain){if(bus_index(bus)>=bus_gain_.size()||!std::isfinite(gain)||gain<0||gain>1)return false;bus_gain_[bus_index(bus)]=gain;return true;}
 AudioVoiceHandle play_stream(AudioStreamBuffer& stream,unsigned sample_rate,AudioBus bus=AudioBus::Music,float gain=1.0f,float pan=0.0f){
  if(!stream.valid()||sample_rate<8000||sample_rate>192000||bus_index(bus)>=bus_gain_.size()||
     !std::isfinite(gain)||gain<0||gain>4||!std::isfinite(pan)||pan< -1||pan>1)return {};
  for(std::size_t i=0;i<voices_.size();++i)if(!voices_[i].active){
   auto& v=voices_[i];v.clip={};v.stream=&stream;v.stream_rate=sample_rate;v.stream_phase=0;v.stream_output_rate=0;v.stream_has_frame=false;v.position=0;v.gain=gain;v.pan=pan;v.bus=bus;v.loop=false;v.active=true;
   if(++v.generation==0)++v.generation;
   return {static_cast<std::uint16_t>(i),v.generation};
  }
  return {};
 }
 void stop_all(){for(auto& v:voices_){v.active=false;v.clip={};v.stream=nullptr;}}
 std::size_t active_voices()const{std::size_t n=0;for(const auto& v:voices_)if(v.active)++n;return n;}
 // Called by the audio render thread. No heap allocation occurs in this method.
 bool mix(float* output,std::size_t frames,unsigned output_rate,unsigned output_channels){
  if(!output||frames==0||output_rate<8000||output_rate>192000||!(output_channels==1||output_channels==2))return false;
  if(frames>(std::numeric_limits<std::size_t>::max)()/output_channels)return false;
  std::fill(output,output+frames*output_channels,0.0f);
  for(auto& v:voices_)if(v.active){
   if(v.stream){
    const float base=v.gain*bus_gain_[bus_index(v.bus)]*master_gain_*(v.bus==AudioBus::Master?1.0f:bus_gain_[bus_index(AudioBus::Master)]);
    if(v.stream_output_rate!=output_rate){
     // Preserve pending skips and round the fractional frame down once.
     if(v.stream_output_rate)v.stream_phase=v.stream_phase*output_rate/v.stream_output_rate;
     v.stream_output_rate=output_rate;
    }
    for(std::size_t frame=0;frame<frames;++frame){
     // Keep a partial frame across callbacks. Skip whole source frames
     // before rendering when downsampling resumed after an underrun.
     while(!v.stream_has_frame){
      const auto state=v.stream->pop_frame(v.stream_left,v.stream_right);
      if(state==StreamRead::End){v.active=false;v.stream=nullptr;break;}
      if(state==StreamRead::Underflow)break;
      if(v.stream_phase>=output_rate)v.stream_phase-=output_rate;
      else v.stream_has_frame=true;
     }
     if(!v.active)break;
     if(!v.stream_has_frame)continue;
     if(output_channels==1)output[frame]+=0.5f*(v.stream_left+v.stream_right)*base;
     else{output[frame*2]+=v.stream_left*base*(v.pan>0?1.0f-v.pan:1.0f);output[frame*2+1]+=v.stream_right*base*(v.pan<0?1.0f+v.pan:1.0f);}
     v.stream_phase+=v.stream_rate;
     if(v.stream_phase>=output_rate){
      v.stream_phase-=output_rate;
      v.stream_has_frame=false;
      // Consume skipped frames even at the end of an output block.
      while(v.stream_phase>=output_rate && v.stream->available_frames()){
       if(v.stream->pop_frame(v.stream_left,v.stream_right)!=StreamRead::Frame)break;
       v.stream_phase-=output_rate;
      }
     }
    }
    if(v.active&&!v.stream_has_frame&&v.stream->finished()&&v.stream->available_frames()==0){v.active=false;v.stream=nullptr;}
    continue;
   }
   const double step=double(v.clip.sample_rate)/output_rate;
   const float base=v.gain*bus_gain_[bus_index(v.bus)]*master_gain_;
   for(std::size_t out_frame=0;out_frame<frames;++out_frame){
    std::size_t src=static_cast<std::size_t>(v.position);
    if(src>=v.clip.frames){if(v.loop){v.position=std::fmod(v.position,double(v.clip.frames));src=static_cast<std::size_t>(v.position);}else{v.active=false;v.clip={};break;}}
    const std::size_t next=(std::min)(src+1,v.clip.frames-1);
    const float frac=static_cast<float>(v.position-src);
    const float left=sample(v,src,0)+(sample(v,next,0)-sample(v,src,0))*frac;
    float right=left;
    if(v.clip.channels==2)right=sample(v,src,1)+(sample(v,next,1)-sample(v,src,1))*frac;
    if(output_channels==1)output[out_frame]+=0.5f*(left+right)*base;
    else{
     const float left_pan=v.pan>0?1.0f-v.pan:1.0f;
     const float right_pan=v.pan<0?1.0f+v.pan:1.0f;
     output[out_frame*2]+=left*base*left_pan;
     output[out_frame*2+1]+=right*base*right_pan;
    }
    v.position+=step;
   }
   if(v.active&&!v.loop&&v.position>=double(v.clip.frames)){v.active=false;v.clip={};}
  }
  for(std::size_t i=0;i<frames*output_channels;++i)output[i]=(std::max)(-1.0f,(std::min)(1.0f,output[i]));
  return true;
 }
};
} // namespace mtb::audio
