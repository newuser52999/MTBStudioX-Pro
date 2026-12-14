#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mtb::audio {
enum class StreamRead : std::uint8_t { Frame, Underflow, End };
class AudioStreamBuffer {
 std::vector<float> samples_;
 const std::size_t mask_;
 const unsigned channels_;
 alignas(64) std::atomic<std::uint64_t> write_{0};
 alignas(64) std::atomic<std::uint64_t> read_{0};
 std::atomic<bool> finished_{false};
 std::atomic<std::uint64_t> underruns_{0};
 static std::size_t capacity_for(std::size_t requested,unsigned channels){
  if(channels<1||channels>2)return 0;
  const auto limit=std::vector<float>{}.max_size()/channels;
  if(limit<2||requested>limit)return 0;
  std::size_t n=2;while(n<requested){if(n>limit/2)return 0;n<<=1;}return n;
 }
public:
 explicit AudioStreamBuffer(std::size_t capacity_frames=16384,unsigned channels=2)
  :samples_(capacity_for(capacity_frames,channels)*channels,0.0f),
   mask_(samples_.empty()?0:samples_.size()/channels-1),
   channels_(channels>=1&&channels<=2?channels:0){}
 AudioStreamBuffer(const AudioStreamBuffer&)=delete;
 AudioStreamBuffer& operator=(const AudioStreamBuffer&)=delete;
 bool valid()const{return channels_!=0&&!samples_.empty();}
 unsigned channels()const{return channels_;}
 std::size_t capacity_frames()const{return valid()?samples_.size()/channels_:0;}
 std::size_t available_frames()const{
  if(!valid())return 0;
  const auto r=read_.load(std::memory_order_acquire),w=write_.load(std::memory_order_acquire);
  return (std::min)(capacity_frames(),static_cast<std::size_t>((w-r)/channels_));
 }
 std::size_t free_frames()const{return capacity_frames()-available_frames();}
 // Single producer only. Pushes complete frames and never allocates.
 std::size_t push(const float* input,std::size_t frames){
  if(!valid()||!input||finished_.load(std::memory_order_acquire))return 0;
  const auto w=write_.load(std::memory_order_relaxed),r=read_.load(std::memory_order_acquire);
  const auto count=std::min(frames,capacity_frames()-static_cast<std::size_t>((w-r)/channels_));
  for(std::size_t f=0;f<count;++f)for(unsigned c=0;c<channels_;++c){
   const auto slot=static_cast<std::size_t>((w/channels_+f)&mask_)*channels_+c;
   const float value=input[f*channels_+c];
   samples_[slot]=std::isfinite(value)?(std::max)(-1.0f,(std::min)(1.0f,value)):0.0f;
  }
  write_.store(w+count*channels_,std::memory_order_release);return count;
 }
 // Single consumer only. The audio thread does not wait for the producer.
 StreamRead pop_frame(float& left,float& right){
  if(!valid())return StreamRead::End;
  const auto r=read_.load(std::memory_order_relaxed),w=write_.load(std::memory_order_acquire);
  if(w-r<channels_){
   if(finished_.load(std::memory_order_acquire)){
    // The producer may have published its last frame after our first load.
    if(write_.load(std::memory_order_acquire)==r)return StreamRead::End;
   }else{
    underruns_.fetch_add(1,std::memory_order_relaxed);left=right=0;return StreamRead::Underflow;
   }
  }
  const auto slot=static_cast<std::size_t>((r/channels_)&mask_)*channels_;
  left=samples_[slot];right=channels_==1?left:samples_[slot+1];
  read_.store(r+channels_,std::memory_order_release);return StreamRead::Frame;
 }
 void finish(){finished_.store(true,std::memory_order_release);}
 bool finished()const{return finished_.load(std::memory_order_acquire);}
 std::uint64_t underruns()const{return underruns_.load(std::memory_order_relaxed);}
 // Only call after producer and consumer have stopped.
 void reset(){
  read_.store(0,std::memory_order_relaxed);write_.store(0,std::memory_order_relaxed);
  underruns_.store(0,std::memory_order_relaxed);finished_.store(false,std::memory_order_release);
 }
};
} // namespace mtb::audio
