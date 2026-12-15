#pragma once
#include "media_timeline_viewport.hpp"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
namespace mtb::sim_make {
class MediaTimelineDragController final {
 MediaTimelineClip original_{};
 std::uint64_t pointer_start_ms_=0,snap_ms_=1;
 TimelineHitPart part_=TimelineHitPart::None;
 bool active_=false;
 static std::uint64_t snap(std::uint64_t value,std::uint64_t grid){
  if(grid<=1U)return value;const auto rem=value%grid;const auto down=value-rem;
  if(rem>=grid-rem&&down<=(std::numeric_limits<std::uint64_t>::max)()-grid)return down+grid;
  return down;
 }
public:
 bool begin(const MediaTimelineViewport& view,const MediaTimelineClip& clip,double pointer_x,std::uint64_t grid_ms=1U){
  const auto hit=view.hit_test(clip,pointer_x);if(hit.part==TimelineHitPart::None||!grid_ms)return false;
  const auto time=view.pixel_to_time(pointer_x);if(!time)return false;
  original_=clip;pointer_start_ms_=*time;snap_ms_=grid_ms;part_=hit.part;active_=true;return true;
 }
 bool update(const MediaTimelineViewport& view,double pointer_x,MediaTimeline& timeline,const AssetCatalog& assets){
  if(!active_)return false;const auto time=view.pixel_to_time(pointer_x);if(!time)return false;
  const auto delta=*time>=pointer_start_ms_?static_cast<std::int64_t>(*time-pointer_start_ms_):-static_cast<std::int64_t>(pointer_start_ms_-*time);
  const auto shifted=[&](std::uint64_t value)->std::optional<std::uint64_t>{
   if(delta<0&&static_cast<std::uint64_t>(-delta)>value)return std::nullopt;
   if(delta>0&&static_cast<std::uint64_t>(delta)>(std::numeric_limits<std::uint64_t>::max)()-value)return std::nullopt;
   return snap(delta<0?value-static_cast<std::uint64_t>(-delta):value+static_cast<std::uint64_t>(delta),snap_ms_);
  };
  if(part_==TimelineHitPart::Body){const auto start=shifted(original_.start_ms);return start&&timeline.move(original_.id,*start,assets);}
  if(part_==TimelineHitPart::LeftEdge){const auto start=shifted(original_.start_ms);if(!start||*start>=original_.end_ms())return false;
   const auto offset=*start-original_.start_ms;
   if(offset> (std::numeric_limits<std::uint64_t>::max)()-original_.source_in_ms)return false;
   return timeline.trim(original_.id,*start,original_.source_in_ms+offset,original_.duration_ms-offset,assets);}
  if(part_==TimelineHitPart::RightEdge){const auto end=shifted(original_.end_ms());if(!end||*end<=original_.start_ms)return false;
   return timeline.trim(original_.id,original_.start_ms,original_.source_in_ms,*end-original_.start_ms,assets);}
  return false;
 }
 void cancel()noexcept{active_=false;part_=TimelineHitPart::None;}
 bool active()const noexcept{return active_;}
};
} // namespace mtb::sim_make
