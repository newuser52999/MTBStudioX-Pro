#pragma once
#include "audio_waveform.hpp"
#include "../Core/media_timeline.hpp"
#include <cstdint>
#include <limits>
#include <vector>
namespace mtb::audio {
struct TimelineWaveformBucket {
 std::uint64_t timeline_start_ms=0,timeline_end_ms=0;
 WaveformPeak peak{};
};
class MediaTimelineWaveform final {
public:
 static bool generate(const mtb::sim_make::MediaTimelineClip& clip,
                      AudioClipView source,std::size_t bucket_count,
                      std::vector<TimelineWaveformBucket>& output){
  if(clip.kind!=mtb::sim_make::MediaClipKind::Audio||!clip.asset_id||
     !source.valid()||!source.sample_rate||!bucket_count||
     clip.start_ms>(std::numeric_limits<std::uint64_t>::max)()-clip.duration_ms||
     bucket_count>1000000U)return false;
  if(clip.source_in_ms>(std::numeric_limits<std::uint64_t>::max)()/source.sample_rate||
     clip.duration_ms>(std::numeric_limits<std::uint64_t>::max)()/source.sample_rate)return false;
  const auto first_frame=clip.source_in_ms*source.sample_rate/1000U;
  const auto frame_count=clip.duration_ms*source.sample_rate/1000U;
  if(first_frame>=source.frames||frame_count==0U||frame_count>source.frames-first_frame)return false;
  const auto buckets=std::min<std::size_t>(bucket_count,static_cast<std::size_t>(frame_count));
  AudioClipView trimmed=source;
  trimmed.samples=source.samples+first_frame*source.channels;
  trimmed.frames=static_cast<std::size_t>(frame_count);
  std::vector<WaveformPeak> peaks;
  if(!AudioWaveform::generate(trimmed,buckets,peaks))return false;
  std::vector<TimelineWaveformBucket> result;
  result.reserve(peaks.size());
  for(std::size_t i=0;i<peaks.size();++i){
   const auto begin=static_cast<std::uint64_t>(i)*clip.duration_ms/peaks.size();
   const auto end=static_cast<std::uint64_t>(i+1U)*clip.duration_ms/peaks.size();
   result.push_back({clip.start_ms+begin,clip.start_ms+end,peaks[i]});
  }
  output=std::move(result);return true;
 }
};
} // namespace mtb::audio
