#pragma once
#include "audio_mixer.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::audio {
enum class SampleFormat : std::uint8_t { Float32, Int16 };
struct AudioFormat {
 unsigned sample_rate=48000;
 unsigned channels=2;
 unsigned frames_per_buffer=512;
 SampleFormat sample_format=SampleFormat::Float32;
 bool valid()const {
  return sample_rate>=8000&&sample_rate<=192000&&
   (channels==1||channels==2||channels==4||channels==6||channels==8)&&
   frames_per_buffer>=64&&frames_per_buffer<=8192&&
   (sample_format==SampleFormat::Float32||sample_format==SampleFormat::Int16);
 }
};
struct AudioDevice {
 std::string id;
 std::string name;
 bool is_default=false;
 bool is_output=true;
 AudioFormat preferred{};
};
// Total frames released to the device minus the frames still queued. Convert
// the cumulative count exactly once so fractional milliseconds do not get
// discarded at every UI tick. Reset on a new stream or a flushed queue.
struct OutputFrameClock {
 std::uint64_t submitted=0;
 bool position_ms(std::uint64_t pending,unsigned rate,std::uint64_t& ms)const noexcept{
  if(!rate||pending>submitted)return false;
  const auto consumed=submitted-pending;
  ms=(consumed/rate)*1000+(consumed%rate)*1000/rate;
  return true;
 }
};
class AudioBackend {
public:
 virtual ~AudioBackend()=default;
 virtual std::vector<AudioDevice> enumerate_outputs()=0;
 virtual bool open(const std::string& device_id,const AudioFormat& format)=0;
 virtual bool start()=0;
 virtual void stop() noexcept=0;
 virtual void close() noexcept=0;
 // Backends without queue information request one block per tick.
 virtual bool writable_frames(std::size_t& frames){(void)frames;return true;}
 virtual bool write(const float* interleaved,std::size_t frames)=0;
};
enum class AudioStatus : std::uint8_t { Unavailable, Stopped, Running, Failed };
class AudioService {
 AudioBackend* backend_=nullptr;
 AudioStatus status_=AudioStatus::Unavailable;
 AudioFormat format_{};
 std::string device_id_;
 float master_gain_=1.0f;
 std::vector<float> submit_buffer_;
public:
 AudioService()=default;
 explicit AudioService(AudioBackend* backend):backend_(backend),status_(backend?AudioStatus::Stopped:AudioStatus::Unavailable){}
 AudioService(const AudioService&)=delete;
 AudioService& operator=(const AudioService&)=delete;
 void set_backend(AudioBackend* backend){
  stop();backend_=backend;status_=backend?AudioStatus::Stopped:AudioStatus::Unavailable;
 }
 AudioStatus status()const{return status_;}
 bool available()const{return backend_!=nullptr;}
 const AudioFormat& format()const{return format_;}
 const std::string& selected_device()const{return device_id_;}
 float master_gain()const{return master_gain_;}
 std::vector<AudioDevice> devices()const{
  if(!backend_)return {};
  auto result=backend_->enumerate_outputs();
  result.erase(std::remove_if(result.begin(),result.end(),[](const AudioDevice& d){
   return !d.is_output||d.id.empty()||!d.preferred.valid();
  }),result.end());
  return result;
 }
 bool configure(const std::string& id,const AudioFormat& format){
  if(!backend_||status_==AudioStatus::Running||id.empty()||!format.valid())return false;
  const auto list=devices();
  if(std::none_of(list.begin(),list.end(),[&](const AudioDevice& d){return d.id==id;}))return false;
  try{submit_buffer_.assign(std::size_t(format.frames_per_buffer)*format.channels,0.0f);}catch(...){return false;}
  device_id_=id;format_=format;status_=AudioStatus::Stopped;return true;
 }
 bool set_master_gain(float gain){
  if(!std::isfinite(gain)||gain<0.0f||gain>1.0f)return false;
  master_gain_=gain;return true;
 }
 bool start(){
  if(!backend_||status_==AudioStatus::Running||device_id_.empty()||!format_.valid())return false;
  if(!backend_->open(device_id_,format_)){status_=AudioStatus::Failed;return false;}
  if(!backend_->start()){backend_->close();status_=AudioStatus::Failed;return false;}
  status_=AudioStatus::Running;return true;
 }
 // Snapshot queue space once. Never advance the mixer for a full device.
 bool render_available(AudioMixer& mixer){
  if(status_!=AudioStatus::Running||!backend_)return false;
  const std::size_t block=format_.frames_per_buffer;
  std::size_t remaining=block;
  if(!backend_->writable_frames(remaining))return false;
  // WASAPI requests four blocks. Bound work on the window thread.
  remaining=(std::min)(remaining,4*block);
  const auto channels=format_.channels;
  while(remaining){
   const auto frames=(std::min)(remaining,block);
   auto* pcm=submit_buffer_.data();
   if(!mixer.mix(pcm,frames,format_.sample_rate,channels==1?1:2))return false;
   if(channels>2){
    // Expand backwards in place to front left/right with silent surrounds.
    for(auto i=frames;i-->0;){
     const float left=pcm[2*i],right=pcm[2*i+1];
     auto* dst=pcm+i*channels;
     dst[0]=left;dst[1]=right;
     std::fill(dst+2,dst+channels,0.0f);
    }
   }
   if(!submit(pcm,frames))return false;
   remaining-=frames;
  }
  return true;
 }
 bool submit(const float* samples,std::size_t frames){
  if(status_!=AudioStatus::Running||!backend_||!samples||frames==0||frames>format_.frames_per_buffer)return false;
  // Backend owns the real-time callback/queue; callers provide finite PCM.
  const std::size_t count=frames*format_.channels;
  if(submit_buffer_.size()<count)return false;
  for(std::size_t i=0;i<count;++i){
   if(!std::isfinite(samples[i]))return false;
   submit_buffer_[i]=samples[i]*master_gain_;
  }
  return backend_->write(submit_buffer_.data(),frames);
 }
 void stop()noexcept{
  if(backend_){backend_->stop();backend_->close();}
  if(backend_)status_=AudioStatus::Stopped;
 }
};
} // namespace mtb::audio
