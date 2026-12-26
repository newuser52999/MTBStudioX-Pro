#pragma once
#include "audio_stream_buffer.hpp"
#include "spatial_audio_stereo.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>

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
  std::shared_ptr<const void> owner{};
  AudioStreamBuffer* stream=nullptr;
  unsigned stream_rate=48000;
  // One source frame costs phase_rate ticks. Integer addition
  // keeps exact rate boundaries across arbitrarily sized callbacks.
  std::uint64_t phase=0;
  unsigned phase_rate=0;
  float stream_left=0,stream_right=0;
  bool stream_has_frame=false;
  std::size_t position=0;
  float gain=1,pan=0;
  bool spatial=false;
  float spatial_left=0,spatial_right=0;
  AudioBus bus=AudioBus::Effects;
  std::uint32_t generation=1;
  bool active=false,loop=false;
 };
 std::array<Voice,voice_capacity> voices_{};
 std::array<float,static_cast<std::size_t>(AudioBus::Count)> bus_gain_{{1,1,1,1,1,1}};
 float master_gain_=1;
 static constexpr std::size_t bus_index(AudioBus b){return static_cast<std::size_t>(b);}
 static bool valid_spatial(const SpatialStereo& s) noexcept {
  return std::isfinite(s.left)&&std::isfinite(s.right)&&
         s.left>=0&&s.left<=4&&s.right>=0&&s.right<=4;
 }
 static float sample(const Voice& v,std::size_t frame,unsigned channel){
  const unsigned src_channel=v.clip.channels==1?0:channel;
  const float value=v.clip.samples[frame*v.clip.channels+src_channel];
  return std::isfinite(value)?(std::max)(-1.0f,(std::min)(1.0f,value)):0.0f;
 }
public:
 AudioVoiceHandle play_from(AudioClipView clip,std::size_t start_frame,AudioBus bus=AudioBus::Effects,float gain=1.0f,float pan=0.0f,bool loop=false){
  if(!clip.valid()||start_frame>=clip.frames||bus_index(bus)>=bus_gain_.size()||!std::isfinite(gain)||gain<0||gain>4||!std::isfinite(pan)||pan< -1||pan>1)return {};
  for(std::size_t i=0;i<voices_.size();++i)if(!voices_[i].active){
   auto& v=voices_[i];v.owner.reset();v.clip=clip;v.stream=nullptr;v.position=start_frame;v.phase=0;v.phase_rate=0;v.gain=gain;v.pan=pan;v.spatial=false;v.bus=bus;v.loop=loop;v.active=true;
   if(++v.generation==0)++v.generation;
   return {static_cast<std::uint16_t>(i),v.generation};
  }
  return {};
 }
 AudioVoiceHandle play(AudioClipView clip,AudioBus bus=AudioBus::Effects,float gain=1.0f,float pan=0.0f,bool loop=false){
  return play_from(clip,0,bus,gain,pan,loop);
 }
 // Retain immutable decoded storage for the full lifetime of the mixer voice.
 // This is the safe path for temporary dialogue/voice assets.
 AudioVoiceHandle play_owned(AudioClipView clip,
                             std::shared_ptr<const void> owner,
                             AudioBus bus=AudioBus::Effects,
                             float gain=1.0f,float pan=0.0f,bool loop=false){
  if(!owner||!clip.valid())return {};
  auto handle=play(clip,bus,gain,pan,loop);
  if(!handle.valid())return {};
  voices_[handle.slot].owner=std::move(owner);
  return handle;
 }
 // Mono point sources: use the original channel gains, not quantized balance.
 // All controls must run on the mixer-owning thread between mix calls.
 // An optional owner retains decoded PCM, as in play_owned.
 AudioVoiceHandle play_spatial(AudioClipView clip,const SpatialStereo& s,
                               AudioBus bus=AudioBus::Effects,bool loop=false,
                               std::shared_ptr<const void> owner={}) {
  if(clip.channels!=1||!valid_spatial(s))return {};
  const auto h=play(clip,bus,1,0,loop);
  if(!h.valid())return {};
  auto& v=voices_[h.slot];
  v.spatial=true;v.spatial_left=s.left;v.spatial_right=s.right;
  v.owner=std::move(owner);
  return h;
 }
 // Immediate update at a block boundary; host must smooth motion if needed.
 bool set_spatial(AudioVoiceHandle h,const SpatialStereo& s) {
  if(!h.valid()||h.slot>=voices_.size()||!valid_spatial(s))return false;
  auto& v=voices_[h.slot];
  if(!v.active||v.generation!=h.generation||!v.spatial)return false;
  v.spatial_left=s.left;v.spatial_right=s.right;
  return true;
 }
 // Next source frame, relative to the start of a stream or absolute
 // for a decoded clip. Read only on the thread that owns mix().
 bool cursor(AudioVoiceHandle h,std::uint64_t& frames,unsigned& rate)const{
  if(!h.valid()||h.slot>=voices_.size())return false;
  const auto& v=voices_[h.slot];
  if(!v.active||v.generation!=h.generation)return false;
  rate=v.stream?v.stream_rate:v.clip.sample_rate;
  frames=v.position;
  if(v.stream&&v.stream_has_frame)--frames;
  return true;
 }
 // Offline consumers can outrun background WAV decoding. This is a
 // non-blocking query on the mix owner thread, in source frame units.
 bool streams_ready(std::size_t source_frames)const{
  for(const auto& v:voices_)if(v.active&&v.stream&&!v.stream->finished()&&
    v.stream->available_frames()<source_frames)return false;
  return true;
 }
 bool stop(AudioVoiceHandle h){
  if(!h.valid()||h.slot>=voices_.size())return false;
  auto& v=voices_[h.slot];if(!v.active||v.generation!=h.generation)return false;
  v.active=false;v.clip={};v.owner.reset();v.stream=nullptr;return true;
 }
 bool set_master_gain(float gain){if(!std::isfinite(gain)||gain<0||gain>1)return false;master_gain_=gain;return true;}
 bool set_bus_gain(AudioBus bus,float gain){if(bus_index(bus)>=bus_gain_.size()||!std::isfinite(gain)||gain<0||gain>1)return false;bus_gain_[bus_index(bus)]=gain;return true;}
 AudioVoiceHandle play_stream(AudioStreamBuffer& stream,unsigned sample_rate,AudioBus bus=AudioBus::Music,float gain=1.0f,float pan=0.0f){
  if(!stream.valid()||sample_rate<8000||sample_rate>192000||bus_index(bus)>=bus_gain_.size()||
     !std::isfinite(gain)||gain<0||gain>4||!std::isfinite(pan)||pan< -1||pan>1)return {};
  for(std::size_t i=0;i<voices_.size();++i)if(!voices_[i].active){
   auto& v=voices_[i];v.owner.reset();v.clip={};v.stream=&stream;v.stream_rate=sample_rate;v.phase=0;v.phase_rate=0;v.stream_has_frame=false;v.position=0;v.gain=gain;v.pan=pan;v.spatial=false;v.bus=bus;v.loop=false;v.active=true;
   if(++v.generation==0)++v.generation;
   return {static_cast<std::uint16_t>(i),v.generation};
  }
  return {};
 }
 void stop_all(){for(auto& v:voices_){v.active=false;v.clip={};v.owner.reset();v.stream=nullptr;}}
 std::size_t active_voices()const{std::size_t n=0;for(const auto& v:voices_)if(v.active)++n;return n;}
 // Called by the audio render thread. No heap allocation occurs in this method.
 bool mix(float* output,std::size_t frames,unsigned output_rate,unsigned output_channels){
  if(!output||frames==0||output_rate<8000||output_rate>192000||!(output_channels==1||output_channels==2))return false;
  if(frames>(std::numeric_limits<std::size_t>::max)()/output_channels)return false;
  std::fill(output,output+frames*output_channels,0.0f);
  for(auto& v:voices_)if(v.active){
   if(v.phase_rate!=output_rate){
    // Preserve pending skips and round the fractional frame down once.
    if(v.phase_rate)v.phase=v.phase*output_rate/v.phase_rate;
    v.phase_rate=output_rate;
   }
   const float master_bus=v.bus==AudioBus::Master?1.0f:bus_gain_[bus_index(AudioBus::Master)];
   const float base=v.gain*bus_gain_[bus_index(v.bus)]*master_gain_*master_bus;
   if(v.stream){
    for(std::size_t frame=0;frame<frames;++frame){
     // Keep a partial frame across callbacks. Skip whole source frames
     // before rendering when downsampling resumed after an underrun.
     while(!v.stream_has_frame){
      const auto state=v.stream->pop_frame(v.stream_left,v.stream_right);
      if(state==StreamRead::End){v.active=false;v.stream=nullptr;break;}
      if(state==StreamRead::Underflow)break;
      ++v.position;
      if(v.phase>=output_rate)v.phase-=output_rate;
      else v.stream_has_frame=true;
     }
     if(!v.active)break;
     if(!v.stream_has_frame)continue;
     if(output_channels==1)output[frame]+=0.5f*(v.stream_left+v.stream_right)*base;
     else{output[frame*2]+=v.stream_left*base*(v.pan>0?1.0f-v.pan:1.0f);output[frame*2+1]+=v.stream_right*base*(v.pan<0?1.0f+v.pan:1.0f);}
     v.phase+=v.stream_rate;
     if(v.phase>=output_rate){
      v.phase-=output_rate;
      v.stream_has_frame=false;
      // Consume skipped frames even at the end of an output block.
      while(v.phase>=output_rate && v.stream->available_frames()){
       if(v.stream->pop_frame(v.stream_left,v.stream_right)!=StreamRead::Frame)break;
       ++v.position;
       v.phase-=output_rate;
      }
     }
    }
    if(v.active&&!v.stream_has_frame&&v.stream->finished()&&v.stream->available_frames()==0){v.active=false;v.stream=nullptr;}
    continue;
   }
   for(std::size_t out_frame=0;out_frame<frames;++out_frame){
    const auto src=v.position;
    const auto next=src+1<v.clip.frames ? src+1 : (v.loop ? 0 : src);
    const float frac=static_cast<float>(v.phase)/output_rate;
    const float left=sample(v,src,0)+(sample(v,next,0)-sample(v,src,0))*frac;
    float right=left;
    if(v.clip.channels==2)right=sample(v,src,1)+(sample(v,next,1)-sample(v,src,1))*frac;
    if(v.spatial){
     if(output_channels==1)output[out_frame]+=left*base*(0.5f*(v.spatial_left+v.spatial_right));
     else{
      output[out_frame*2]+=left*base*v.spatial_left;
      output[out_frame*2+1]+=left*base*v.spatial_right;
     }
    }
    else if(output_channels==1)output[out_frame]+=0.5f*(left+right)*base;
    else{
     const float left_pan=v.pan>0?1.0f-v.pan:1.0f;
     const float right_pan=v.pan<0?1.0f+v.pan:1.0f;
     output[out_frame*2]+=left*base*left_pan;
     output[out_frame*2+1]+=right*base*right_pan;
    }
    v.phase+=v.clip.sample_rate;
    if(v.phase>=output_rate){
     const auto advance=static_cast<std::size_t>(v.phase/output_rate);
     v.phase%=output_rate;
     const auto remaining=v.clip.frames-src;
     if(advance<remaining)v.position+=advance;
     else if(v.loop)v.position=(advance-remaining)%v.clip.frames;
     else{v.active=false;v.clip={};v.owner.reset();break;}
    }
   }
  }
  for(std::size_t i=0;i<frames*output_channels;++i)output[i]=(std::max)(-1.0f,(std::min)(1.0f,output[i]));
  return true;
 }
};
} // namespace mtb::audio
