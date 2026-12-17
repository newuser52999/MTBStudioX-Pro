#pragma once
#include "media_timeline_viewport.hpp"
#include "media_timeline_snap_grid.hpp"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
namespace mtb::sim_make {
class MediaTimelineDragController final {
 MediaTimelineClip original_{};
 std::uint64_t pointer_start_ms_=0;
 MediaTimelineSnapGrid snap_grid_{};
 TimelineHitPart part_=TimelineHitPart::None;
 bool active_=false;
public:
 bool begin(const MediaTimelineViewport& view,const MediaTimelineClip& clip,double pointer_x,std::uint64_t grid_ms=1U){
  const auto hit=view.hit_test(clip,pointer_x);if(hit.part==TimelineHitPart::None||!grid_ms)return false;
  const auto time=view.pixel_to_time(pointer_x);if(!time)return false;
  if(!snap_grid_.configure(grid_ms==1U?TimelineSnapMode::Off:TimelineSnapMode::FixedInterval,grid_ms))return false;
  original_=clip;pointer_start_ms_=*time;part_=hit.part;active_=true;return true;
 }
 bool update(const MediaTimelineViewport& view,double pointer_x,MediaTimeline& timeline,const AssetCatalog& assets){
  if(!active_)return false;
  const auto time=view.pixel_to_time(pointer_x);if(!time)return false;
  const auto shifted=[&](std::uint64_t value)->std::optional<std::uint64_t>{
   std::uint64_t target=value;
   if(*time<pointer_start_ms_){const auto delta=pointer_start_ms_-*time;if(delta>value)return std::nullopt;target=value-delta;}
   else{const auto delta=*time-pointer_start_ms_;if(delta>(std::numeric_limits<std::uint64_t>::max)()-value)return std::nullopt;target=value+delta;}
   return snap_grid_.snap(target);
  };
  if(part_==TimelineHitPart::Body){
   const auto start=shifted(original_.start_ms);
   return start&&timeline.move(original_.id,*start,assets);
  }
  if(part_==TimelineHitPart::LeftEdge){
   const auto start=shifted(original_.start_ms);if(!start||*start>=original_.end_ms())return false;
   std::uint64_t source_in=original_.source_in_ms;
   if(*start>=original_.start_ms){const auto trim=*start-original_.start_ms;if(trim>(std::numeric_limits<std::uint64_t>::max)()-source_in)return false;source_in+=trim;}
   else{const auto extend=original_.start_ms-*start;if(extend>source_in)return false;source_in-=extend;}
   return timeline.trim(original_.id,*start,source_in,original_.end_ms()-*start,assets);
  }
  if(part_==TimelineHitPart::RightEdge){
   const auto end=shifted(original_.end_ms());if(!end||*end<=original_.start_ms)return false;
   return timeline.trim(original_.id,original_.start_ms,original_.source_in_ms,*end-original_.start_ms,assets);
  }
  return false;
 }
 void cancel()noexcept{active_=false;part_=TimelineHitPart::None;}
 bool active()const noexcept{return active_;}
};
} // namespace mtb::sim_make
