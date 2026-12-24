#pragma once
#include "audio_mixer.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>
#include <utility>

namespace mtb::audio {
struct WaveformPeak {
 float minimum=0.0f;
 float maximum=0.0f;
 float rms=0.0f;
};
class AudioWaveform {
public:
 // Produces display-ready min/max/RMS peaks from interleaved PCM. Each bucket
 // covers a deterministic range of source frames and combines all channels.
 static bool generate(AudioClipView clip,std::size_t bucket_count,
                      std::vector<WaveformPeak>& output){
  if(!clip.valid()||bucket_count==0||bucket_count>clip.frames)return false;
  std::vector<WaveformPeak> result;
  result.reserve(bucket_count);
  for(std::size_t bucket=0;bucket<bucket_count;++bucket){
   const std::size_t begin=bucket*clip.frames/bucket_count;
   const std::size_t end=(bucket+1)*clip.frames/bucket_count;
   if(end<=begin)return false;
   WaveformPeak peak{};
   peak.minimum=clip.samples[begin*clip.channels];
   peak.maximum=peak.minimum;
   long double squares=0.0;
   std::size_t count=0;
   for(std::size_t frame=begin;frame<end;++frame){
    for(unsigned channel=0;channel<clip.channels;++channel){
     const float sample=clip.samples[frame*clip.channels+channel];
     if(!std::isfinite(sample))return false;
     peak.minimum=std::min(peak.minimum,sample);
     peak.maximum=std::max(peak.maximum,sample);
     squares+=static_cast<long double>(sample)*sample;
     ++count;
    }
   }
   peak.rms=static_cast<float>(std::sqrt(squares/count));
   result.push_back(peak);
  }
  output=std::move(result);
  return true;
 }
};
} // namespace mtb::audio
