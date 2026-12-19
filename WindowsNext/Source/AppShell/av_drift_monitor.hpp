#pragma once
#include <cstdint>
#include <cstdlib>
#include <string>

namespace mtb::app {
// Collects the viewport's audio/video drift during playback so a hardware pass
// can read measured numbers off the status line instead of judging by eye.
//
// drift_ms is the shared playhead minus the start time of the frame on screen
// (TimelineViewport::drift_ms). Positive means the picture is behind the sound.
// A decoder shows the frame that covers the playhead, so positive drift up to
// one frame length is normal. The limits follow ITU-R BT.1359 detectability:
// sound ahead of picture by more than 45 ms, or behind it by more than 125 ms.
//
// Statistics restart on a seek, when video stops showing and when the project
// changes, so each measured stretch covers continuous playback only.
class AvDriftMonitor {
public:
 static constexpr std::int64_t sound_ahead_limit_ms=45;
 static constexpr std::int64_t sound_behind_limit_ms=125;

 // Call once per media update. A sample is taken only when the viewport shows
 // a new video frame (its revision changed), so idle ticks do not count.
 void observe(bool showing_video,std::int64_t drift_ms,std::uint64_t viewport_revision,
              std::uint64_t seek_revision){
  if(!showing_video){reset();return;}
  if(seek_revision!=seek_revision_){reset();seek_revision_=seek_revision;}
  if(has_revision_&&viewport_revision==viewport_revision_)return;
  has_revision_=true;viewport_revision_=viewport_revision;
  current_ms_=drift_ms;
  if(!samples_||drift_ms<min_ms_)min_ms_=drift_ms;
  if(!samples_||drift_ms>max_ms_)max_ms_=drift_ms;
  if(outside(drift_ms))++outside_;
  ++samples_;
 }
 void reset()noexcept{
  samples_=outside_=0;current_ms_=min_ms_=max_ms_=0;has_revision_=false;viewport_revision_=0;
 }

 static bool outside(std::int64_t drift_ms){
  return drift_ms>sound_ahead_limit_ms||drift_ms< -sound_behind_limit_ms;
 }
 bool active()const{return samples_!=0;}
 std::int64_t current_ms()const{return current_ms_;}
 std::int64_t min_ms()const{return min_ms_;}
 std::int64_t max_ms()const{return max_ms_;}
 std::uint64_t samples()const{return samples_;}
 std::uint64_t outside_samples()const{return outside_;}

 // One status line, empty while no video plays.
 std::wstring text()const{
  if(!samples_)return {};
  std::wstring line=L"A/V drift: "+std::to_wstring(current_ms_)+L" ms (range "+
   std::to_wstring(min_ms_)+L" to "+std::to_wstring(max_ms_)+L" ms over "+
   std::to_wstring(samples_)+(samples_==1?L" frame)":L" frames)");
  if(outside_)line+=L" | "+std::to_wstring(outside_)+L" outside sync limits";
  return line;
 }

private:
 std::uint64_t samples_=0,outside_=0,viewport_revision_=0,seek_revision_=0;
 std::int64_t current_ms_=0,min_ms_=0,max_ms_=0;
 bool has_revision_=false;
};
}
