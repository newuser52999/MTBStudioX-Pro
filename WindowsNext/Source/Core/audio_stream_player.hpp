#pragma once
#include "wav_stream_decoder.hpp"
#include <atomic>
#include <chrono>
#include <string>
#include <thread>

namespace mtb::audio {
// Owns the bounded decode queue and background WAV producer.
// Keep this object alive until its mixer voice has been stopped.
class AudioStreamPlayer {
 AudioStreamBuffer buffer_;
 WavStreamDecoder decoder_;
 std::thread worker_;
 std::atomic<bool> stop_requested_{false};
 std::atomic<bool> running_{false};
 std::atomic<bool> failed_{false};
 unsigned sample_rate_=0;
 void run(){
  running_.store(true,std::memory_order_release);
  while(!stop_requested_.load(std::memory_order_acquire)&&!buffer_.finished()){
   // Sleep while the queue is full rather than waking for every sample.
   if(buffer_.free_frames()==0||(!decoder_.pump(buffer_)&&!buffer_.finished()))
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  failed_.store(decoder_.failed(),std::memory_order_release);
  running_.store(false,std::memory_order_release);
 }
public:
 explicit AudioStreamPlayer(std::size_t buffer_frames=16384,std::size_t decode_chunk_frames=2048,unsigned channels=2)
  :buffer_(buffer_frames,channels),decoder_(decode_chunk_frames){}
 AudioStreamPlayer(const AudioStreamPlayer&)=delete;
 AudioStreamPlayer& operator=(const AudioStreamPlayer&)=delete;
 ~AudioStreamPlayer(){stop();}
 bool start(const std::filesystem::path& path,std::uint64_t start_ms=0,std::uint64_t end_ms=0){
  if(worker_.joinable()||!buffer_.valid()||!decoder_.open(path))return false;
  if(decoder_.channels()!=buffer_.channels()||!decoder_.select_ms(start_ms,end_ms)){decoder_.close();return false;}
  sample_rate_=decoder_.sample_rate();buffer_.reset();stop_requested_.store(false,std::memory_order_release);
  failed_=false;
  // Prime one bounded block on the transport thread before exposing the
  // queue to the mixer. All subsequent reads happen on the worker.
  if(!decoder_.pump(buffer_)){failed_=true;decoder_.close();sample_rate_=0;return false;}
  if(buffer_.finished()){decoder_.close();return true;}
  try{worker_=std::thread([this]{run();});}
  catch(...){decoder_.close();sample_rate_=0;return false;}
  return true;
 }
 void stop(){
  stop_requested_.store(true,std::memory_order_release);
  if(worker_.joinable())worker_.join();
  decoder_.close();running_.store(false,std::memory_order_release);
  buffer_.finish();
 }
 bool failed()const{return failed_.load(std::memory_order_acquire);}
 bool running()const{return running_.load(std::memory_order_acquire);}
 bool finished()const{return buffer_.finished()&&buffer_.available_frames()==0;}
 unsigned sample_rate()const{return sample_rate_;}
 AudioStreamBuffer& buffer(){return buffer_;}
 const AudioStreamBuffer& buffer()const{return buffer_;}
};
} // namespace mtb::audio
