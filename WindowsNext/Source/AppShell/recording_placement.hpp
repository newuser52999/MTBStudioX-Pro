#pragma once
#include "../Core/media_timeline.hpp"

namespace mtb::app {
// Use identical placement rules in the editor and the standalone importer.
// Timeline order is by start, track and ID. A later sound or caption affects
// append placement but must never become the target for video sync.
struct RecordingPlacement {
 std::uint64_t append_ms=0;
 const sim_make::MediaTimelineClip* video=nullptr;
};
inline RecordingPlacement recording_placement(const sim_make::MediaTimeline& timeline){
 RecordingPlacement result;
 for(const auto& clip:timeline.clips()){
  if(clip.end_ms()>result.append_ms)result.append_ms=clip.end_ms();
  if(clip.kind==sim_make::MediaClipKind::Video)result.video=&clip;
 }
 return result;
}
inline bool recording_fits(std::uint64_t start_ms,std::uint64_t duration_ms){
 constexpr std::uint64_t day=24ull*60*60*1000;
 return duration_ms>0&&start_ms<=day&&duration_ms<=day-start_ms;
}
}
