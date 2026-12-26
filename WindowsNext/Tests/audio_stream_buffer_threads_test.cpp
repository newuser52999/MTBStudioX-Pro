// AudioStreamBuffer is the lock-free ring between the WAV decoder thread and
// the audio callback. audio_stream_buffer_test checks it on one thread through
// the mixer; this test checks the ring itself against a simple model across
// many wrap-arounds, and with a real producer and consumer thread (build with
// -fsanitize=thread to check the memory ordering).
#include "../Source/Core/audio_stream_buffer.hpp"
#include <cassert>
#include <atomic>
#include <cstdint>
#include <deque>
#include <limits>
#include <thread>
#include <utility>
#include <vector>

using mtb::audio::AudioStreamBuffer;
using mtb::audio::StreamRead;

namespace {
// Exactly representable values inside [-1,1], so the ring's clamp never changes them.
float value_for(std::uint64_t frame,unsigned channel){
 const float v=static_cast<float>(frame%2048)/2048.0f;
 return channel==0?v:-v;
}

// Deterministic generator so every run walks the same push/pop pattern.
struct Lcg {
 std::uint64_t state;
 unsigned next(unsigned bound){state=state*6364136223846793005ull+1442695040888963407ull;return static_cast<unsigned>((state>>33)%bound);}
};

void model_check(unsigned channels,std::size_t capacity){
 AudioStreamBuffer ring(capacity,channels);
 assert(ring.valid()&&ring.channels()==channels&&ring.capacity_frames()==capacity);
 std::deque<std::pair<float,float>> model;
 std::uint64_t written=0,underruns=0;
 Lcg random{channels*1000u+capacity};
 std::vector<float> block;
 for(int step=0;step<20000;++step){
  if(random.next(2)){
   const unsigned want=random.next(static_cast<unsigned>(capacity)+3);
   block.assign(std::size_t(want)*channels,0.0f);
   for(unsigned f=0;f<want;++f)for(unsigned c=0;c<channels;++c)block[std::size_t(f)*channels+c]=value_for(written+f,c);
   const auto room=capacity-model.size();
   const auto pushed=ring.push(block.data(),want);
   // Only whole frames that fit go in; the rest are left for the caller.
   assert(pushed==(want<room?want:room));
   for(std::size_t f=0;f<pushed;++f)
    model.emplace_back(value_for(written+f,0),channels==1?value_for(written+f,0):value_for(written+f,1));
   written+=pushed;
  }else{
   const unsigned reads=random.next(static_cast<unsigned>(capacity)+3);
   for(unsigned k=0;k<reads;++k){
    float left=7,right=7;
    const auto result=ring.pop_frame(left,right);
    if(model.empty()){
     assert(result==StreamRead::Underflow&&left==0&&right==0);
     ++underruns;
    }else{
     assert(result==StreamRead::Frame&&left==model.front().first&&right==model.front().second);
     model.pop_front();
    }
   }
  }
  assert(ring.available_frames()==model.size());
  assert(ring.free_frames()==capacity-model.size());
  assert(ring.underruns()==underruns);
 }
 // Many trips round the ring, so the index masking was exercised.
 assert(written>capacity*100);

 // After finish the remaining frames still come out, then End, and nothing more goes in.
 ring.finish();
 const float extra[2]={0.5f,0.5f};
 assert(ring.push(extra,1)==0);
 while(!model.empty()){
  float left=0,right=0;
  assert(ring.pop_frame(left,right)==StreamRead::Frame&&left==model.front().first);
  model.pop_front();
 }
 float left=0,right=0;
 assert(ring.pop_frame(left,right)==StreamRead::End);
 assert(ring.pop_frame(left,right)==StreamRead::End);
 assert(ring.underruns()==underruns); // End is not an underrun

 // reset makes the same ring usable again.
 ring.reset();
 assert(!ring.finished()&&ring.available_frames()==0&&ring.underruns()==0);
 assert(ring.push(extra,1)==1&&ring.pop_frame(left,right)==StreamRead::Frame&&left==0.5f);
}

// One producer and one consumer thread. Every frame must arrive once, in
// order, with both channels from the same frame, and End only after the last.
void thread_check(unsigned channels,std::size_t capacity,std::uint64_t total,bool finish_right_after_last){
 AudioStreamBuffer ring(capacity,channels);
 assert(ring.valid());
 std::thread producer([&]{
  std::vector<float> block;
  std::uint64_t sent=0;
  unsigned size=1;
  while(sent<total){
   size=size%13+1; // vary the block size so pushes straddle the wrap point
   const auto want=static_cast<std::size_t>(std::min<std::uint64_t>(size,total-sent));
   block.assign(want*channels,0.0f);
   for(std::size_t f=0;f<want;++f)for(unsigned c=0;c<channels;++c)block[f*channels+c]=value_for(sent+f,c);
   const auto pushed=ring.push(block.data(),want);
   sent+=pushed;
   if(pushed<want)std::this_thread::yield();
  }
  if(!finish_right_after_last)std::this_thread::yield();
  ring.finish();
 });
 std::uint64_t received=0;
 bool ended=false;
 while(!ended){
  float left=0,right=0;
  switch(ring.pop_frame(left,right)){
   case StreamRead::Frame:
    assert(received<total);
    assert(left==value_for(received,0));
    assert(right==(channels==1?value_for(received,0):value_for(received,1)));
    ++received;
    break;
   case StreamRead::Underflow:
    assert(left==0&&right==0);
    std::this_thread::yield();
    break;
   case StreamRead::End:
    ended=true;
    break;
  }
 }
 producer.join();
 // End must never come while frames the producer published are still waiting.
 assert(received==total);
 assert(ring.available_frames()==0);
}

// The consumer waits on an empty ring while the producer pushes its last
// frame and finishes straight away. If pop_frame trusted its first look at
// the write index once it saw "finished", that frame would be dropped.
// Returns how many of the rounds lost their frame (must be zero).
unsigned last_frame_check(unsigned rounds){
 unsigned lost=0;
 for(unsigned round=0;round<rounds;++round){
  AudioStreamBuffer ring(2,1);
  std::atomic<bool> waiting{false};
  std::thread producer([&]{
   while(!waiting.load(std::memory_order_acquire))std::this_thread::yield();
   const float last=0.25f;
   while(ring.push(&last,1)!=1){}
   ring.finish();
  });
  bool got=false,ended=false;
  while(!ended){
   float left=0,right=0;
   const auto result=ring.pop_frame(left,right);
   if(result==StreamRead::Frame){assert(left==0.25f&&!got);got=true;}
   else if(result==StreamRead::End)ended=true;
   else waiting.store(true,std::memory_order_release);
  }
  producer.join();
  if(!got)++lost;
 }
 return lost;
}
}

int main(){
 // Model checks at the smallest ring, an odd request rounded up, and mono.
 model_check(2,2);
 model_check(2,8);
 model_check(1,4);
 model_check(1,16);
 {
  AudioStreamBuffer rounded(5,2);
  assert(rounded.valid()&&rounded.capacity_frames()==8);
  AudioStreamBuffer tiny(0,1);
  assert(tiny.valid()&&tiny.capacity_frames()==2);
 }

 // Rings that cannot work refuse everything instead of reading out of bounds.
 for(auto channels:{0u,3u}){
  AudioStreamBuffer bad(16,channels);
  assert(!bad.valid()&&bad.channels()==0&&bad.capacity_frames()==0&&bad.available_frames()==0);
  const float data[6]={0.1f,0.2f,0.3f,0.4f,0.5f,0.6f};
  assert(bad.push(data,1)==0);
  float left=1,right=1;
  assert(bad.pop_frame(left,right)==StreamRead::End);
 }
 {
  AudioStreamBuffer huge(std::numeric_limits<std::size_t>::max(),2);
  assert(!huge.valid()&&huge.capacity_frames()==0);
  AudioStreamBuffer ok(16,2);
  assert(ok.push(nullptr,4)==0&&ok.available_frames()==0);
 }

 // Two threads: tight rings force constant wrap and full/empty switches.
 thread_check(2,2,50000,true);
 thread_check(2,64,200000,false);
 thread_check(1,4,100000,true);
 thread_check(1,1024,200000,false);
 // Producer finishes at once after its last push, many times, so the
 // consumer often sees the finished flag before the last frames.
 for(int round=0;round<200;++round)thread_check(2,4,37,true);
 assert(last_frame_check(2000)==0);
 return 0;
}
