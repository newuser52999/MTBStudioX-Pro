#include "../Source/Core/media_timeline_waveform.hpp"
#include <cmath>
#include <limits>
#include <vector>
using namespace mtb::audio;
int main(){
 std::vector<float> pcm(3200U,0.0f);
 for(std::size_t i=1600U;i<3200U;++i)pcm[i]=i%2U?0.5f:-0.5f;
 AudioClipView source{pcm.data(),1600U,8000U,2U};
 mtb::sim_make::MediaTimelineClip clip;
 clip.id=1;clip.track_id=1;clip.asset_id=2;clip.kind=mtb::sim_make::MediaClipKind::Audio;
 clip.start_ms=500;clip.source_in_ms=100;clip.duration_ms=100;
 // 100 ms at 8 kHz is 800 source frames, two channels.
 std::vector<TimelineWaveformBucket> buckets;
 if(!MediaTimelineWaveform::generate(clip,source,4U,buckets))return 1;
 if(buckets.size()!=4U||buckets.front().timeline_start_ms!=500U||
    buckets.back().timeline_end_ms!=600U)return 2;
 for(std::size_t i=0;i<buckets.size();++i){
  if(buckets[i].timeline_start_ms!=500U+i*25U||
     buckets[i].timeline_end_ms!=525U+i*25U)return 3;
  if(std::fabs(buckets[i].peak.minimum+0.5f)>0.0001f||
     std::fabs(buckets[i].peak.maximum-0.5f)>0.0001f)return 4;
 }
 const auto before=buckets.size();
 clip.kind=mtb::sim_make::MediaClipKind::Video;
 if(MediaTimelineWaveform::generate(clip,source,4U,buckets)||buckets.size()!=before)return 5;
 clip.kind=mtb::sim_make::MediaClipKind::Audio;clip.source_in_ms=1000U;
 if(MediaTimelineWaveform::generate(clip,source,4U,buckets)||buckets.size()!=before)return 6;
 clip.source_in_ms=100U;clip.start_ms=(std::numeric_limits<std::uint64_t>::max)()-10U;
 if(MediaTimelineWaveform::generate(clip,source,4U,buckets))return 7;
 return 0;
}