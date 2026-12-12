#pragma once
#include "media_timeline.hpp"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace mtb::sim_make {
// Deterministic millisecond timeline clock. The UI and playback backends can
// sample one clock so video, audio and subtitles share the same playhead.
class MediaTimelinePlayback {
 const MediaTimeline* timeline_=nullptr;
 std::uint64_t position_ms_=0;
 bool playing_=false;
 std::uint64_t seek_revision_=0;
public:
 explicit MediaTimelinePlayback(const MediaTimeline* timeline=nullptr):timeline_(timeline){}
 void bind(const MediaTimeline* timeline){timeline_=timeline;position_ms_=0;playing_=false;++seek_revision_;}
 const MediaTimeline* timeline()const{return timeline_;}
 std::uint64_t position_ms()const{return position_ms_;}
 bool playing()const{return playing_;}
 std::uint64_t seek_revision()const{return seek_revision_;}
 std::uint64_t duration_ms()const{
  std::uint64_t end=0;
  if(timeline_)for(const auto& clip:timeline_->clips())end=std::max(end,clip.end_ms());
  return end;
 }
 bool seek(std::uint64_t position){
  const auto duration=duration_ms();
  if(position>duration)return false;
  position_ms_=position;++seek_revision_;return true;
 }
 bool play(){if(!timeline_||!timeline_->size()||position_ms_>=duration_ms())return false;playing_=true;return true;}
 void pause(){playing_=false;}
 void stop(){playing_=false;position_ms_=0;++seek_revision_;}
 void advance(std::uint64_t elapsed_ms){
  if(!playing_||!timeline_)return;
  const auto duration=duration_ms();
  if(elapsed_ms>=duration-position_ms_){position_ms_=duration;playing_=false;}
  else position_ms_+=elapsed_ms;
 }
 std::vector<const MediaTimelineClip*> active_clips()const{
  std::vector<const MediaTimelineClip*> result;
  if(!timeline_)return result;
  for(const auto& clip:timeline_->clips())
   if(position_ms_>=clip.start_ms&&position_ms_<clip.end_ms())result.push_back(&clip);
  return result;
 }
};
} // namespace mtb::sim_make
