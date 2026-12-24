#pragma once
#include <cstdint>
#include <cstddef>
#include <ostream>
#include <vector>

namespace mtb::video {
// Stereo PCM at 48 kHz. Called only on the thread submitting WASAPI blocks.
class RecordingAudio {
 static constexpr std::uint64_t rate=48000;
 // The mixer may refill four 10 ms blocks in a single timer callback.
 static constexpr std::uint64_t jitter=rate*40/1000;
 std::uint64_t cursor=0,phase=0;
 unsigned source_rate=0;
 std::vector<float> converted;
public:
 void reset(){cursor=phase=source_rate=0;}
 std::uint64_t frames()const{return cursor;}
 bool append(std::ostream& pcm,const float* data,std::size_t count,unsigned hz,
             unsigned channels,std::uint64_t elapsed_us){
  if(!data||!count||hz<8000||hz>192000||!channels||channels>8||count>8192)return false;
  const auto clock=elapsed_us/1000000*rate+(elapsed_us%1000000)*rate/1000000;
  // Callback time identifies the start and real interruptions only. Never
  // overwrite queued samples or cut the beginning off a back-to-back block.
  if(!source_rate||clock>cursor+jitter){
   cursor=clock;
   phase=0;
   if(cursor)pcm.seekp(std::streamoff(cursor*2*sizeof(float)));
  }
  if(source_rate!=hz){source_rate=hz;phase=0;}
  if(hz==rate&&channels==2){
   pcm.write(reinterpret_cast<const char*>(data),std::streamsize(count*2*sizeof(float)));
   cursor+=count;
  }else{
   // Keep the fractional source position across block boundaries.
   converted.clear();
   while(phase<count*rate){
    const auto* p=data+(phase/rate)*channels;
    converted.push_back(p[0]);
    converted.push_back(p[channels==1?0:1]);
    phase+=hz;
   }
   phase-=count*rate;
   if(!converted.empty())pcm.write(reinterpret_cast<const char*>(converted.data()),
                                   std::streamsize(converted.size()*sizeof(float)));
   cursor+=converted.size()/2;
  }
  return bool(pcm);
 }
};
}
