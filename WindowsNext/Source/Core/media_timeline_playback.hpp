#pragma once
#include "media_timeline.hpp"
#include <algorithm>
#include <cstdint>
#include <vector>
#include <utility>

namespace mtb::sim_make {
// Deterministic millisecond timeline clock. The UI and playback backends can
// sample one clock so video, audio and subtitles share the same playhead.
class MediaTimelinePlayback {
 friend struct ProjectTimeline;
 const MediaTimeline* timeline_=nullptr;
 std::uint64_t position_ms_=0;
 // Extra length beyond the last clip, for content drawn from the same clock
 // but not stored as clips (the project's dialogue lines).
 std::uint64_t tail_ms_=0;
 bool playing_=false,preview_=false;
 std::uint64_t seek_revision_=0;
public:
 explicit MediaTimelinePlayback(const MediaTimeline* timeline=nullptr):timeline_(timeline){}
 void bind(const MediaTimeline* timeline){timeline_=timeline;position_ms_=0;tail_ms_=0;playing_=preview_=false;++seek_revision_;}
 const MediaTimeline* timeline()const{return timeline_;}
 std::uint64_t position_ms()const{return position_ms_;}
 // A paused/positioned clock can display pictures without scheduling audio.
 bool previewing()const{return preview_;}
 bool playing()const{return playing_;}
 std::uint64_t seek_revision()const{return seek_revision_;}
 // End of the last clip: where a new clip is appended.
 std::uint64_t clips_end_ms()const{
  std::uint64_t end=0;
  if(timeline_)for(const auto& clip:timeline_->clips())end=std::max(end,clip.end_ms());
  return end;
 }
 // How far the playhead can go: the last clip or the tail, whichever is later.
 std::uint64_t duration_ms()const{return timeline_?std::max(clips_end_ms(),tail_ms_):0;}
 std::uint64_t tail_ms()const{return tail_ms_;}
 // Sets the tail. A playhead left past the new end is pulled back to it and
 // stops; a playhead at the end stops. Nothing changes when the end is unchanged.
 void set_tail_ms(std::uint64_t tail){
  tail=std::min<std::uint64_t>(tail,24ull*60ull*60ull*1000ull);
  if(tail==tail_ms_)return;
  tail_ms_=tail;
  const auto duration=duration_ms();
  if(position_ms_>duration){position_ms_=duration;++seek_revision_;}
  if(position_ms_>=duration)playing_=preview_=false;
 }
 bool seek(std::uint64_t position){
  const auto duration=duration_ms();
  if(position>duration)return false;
  position_ms_=position;
  preview_=position<duration;
  if(!preview_)playing_=false;
  ++seek_revision_;return true;
 }
 bool play(){if(!timeline_||position_ms_>=duration_ms())return false;playing_=preview_=true;return true;}
 void pause(){playing_=false;}
 void stop(){playing_=preview_=false;position_ms_=0;++seek_revision_;}
 void advance(std::uint64_t elapsed_ms){
  if(!playing_||!timeline_)return;
  const auto duration=duration_ms();
  if(position_ms_>=duration||elapsed_ms>=duration-position_ms_){position_ms_=duration;playing_=preview_=false;}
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

// A project owns both objects. Preserve playhead state across session transfers
// without retaining the source session's timeline address.
struct ProjectTimeline {
 MediaTimeline clips;
 MediaTimelinePlayback clock{&clips};
 ProjectTimeline()=default;
 ProjectTimeline(const ProjectTimeline& other):clips(other.clips),clock(other.clock){clock.timeline_=&clips;}
 ProjectTimeline(ProjectTimeline&& other) noexcept:clips(std::move(other.clips)),clock(other.clock){
  clock.timeline_=&clips;
  other.clock.bind(&other.clips);
 }
 ProjectTimeline& operator=(const ProjectTimeline& other){
  if(this!=&other){clips=other.clips;clock=other.clock;clock.timeline_=&clips;}
  return *this;
 }
 ProjectTimeline& operator=(ProjectTimeline&& other) noexcept{
  if(this!=&other){
   clips=std::move(other.clips);
   clock=other.clock;
   clock.timeline_=&clips;
   other.clock.bind(&other.clips);
  }
  return *this;
 }
};
} // namespace mtb::sim_make
