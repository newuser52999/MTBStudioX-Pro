#pragma once
#include "media_timeline.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>
namespace mtb::sim_make {
enum class TimelineHitPart : std::uint8_t { None, Body, LeftEdge, RightEdge };
struct TimelineClipHit { std::uint64_t clip_id=0; TimelineHitPart part=TimelineHitPart::None; };
struct TimelineClipRect { std::uint64_t clip_id=0; double left=0,right=0; };
class MediaTimelineViewport final {
 double pixels_per_second_=100.0;
 std::uint64_t scroll_ms_=0;
 double width_=0;
public:
 bool configure(double width,double pixels_per_second,std::uint64_t scroll_ms) noexcept {
  if(!std::isfinite(width)||!std::isfinite(pixels_per_second)||width<0.0||
     pixels_per_second<1.0||pixels_per_second>10000.0)return false;
  width_=width;pixels_per_second_=pixels_per_second;scroll_ms_=scroll_ms;return true;
 }
 double width()const noexcept{return width_;}
 double pixels_per_second()const noexcept{return pixels_per_second_;}
 std::uint64_t scroll_ms()const noexcept{return scroll_ms_;}
 bool set_zoom(double value)noexcept{
  if(!std::isfinite(value)||value<1.0||value>10000.0)return false;
  pixels_per_second_=value;return true;
 }
 void scroll_to(std::uint64_t value)noexcept{scroll_ms_=value;}
 std::optional<double> time_to_pixel(std::uint64_t time_ms)const noexcept{
  if(time_ms<scroll_ms_)return std::nullopt;
  const auto delta=time_ms-scroll_ms_;
  const long double px=static_cast<long double>(delta)*pixels_per_second_/1000.0L;
  if(px>static_cast<long double>((std::numeric_limits<double>::max)()))return std::nullopt;
  return static_cast<double>(px);
 }
 std::optional<std::uint64_t> pixel_to_time(double pixel)const noexcept{
  if(!std::isfinite(pixel)||pixel<0.0)return std::nullopt;
  const long double delta=static_cast<long double>(pixel)*1000.0L/pixels_per_second_;
  if(delta>static_cast<long double>((std::numeric_limits<std::uint64_t>::max)()-scroll_ms_))return std::nullopt;
  return scroll_ms_+static_cast<std::uint64_t>(delta);
 }
 std::optional<TimelineClipRect> clip_rect(const MediaTimelineClip& clip)const noexcept{
  if(!clip.duration_ms||clip.start_ms>(std::numeric_limits<std::uint64_t>::max)()-clip.duration_ms)return std::nullopt;
  const auto left=time_to_pixel(clip.start_ms),right=time_to_pixel(clip.end_ms());
  if(!left||!right)return std::nullopt;
  return TimelineClipRect{clip.id,*left,*right};
 }
 TimelineClipHit hit_test(const MediaTimelineClip& clip,double pixel,double edge_tolerance=6.0)const noexcept{
  if(!std::isfinite(pixel)||!std::isfinite(edge_tolerance)||edge_tolerance<0.0)return {};
  const auto rect=clip_rect(clip);if(!rect||pixel<rect->left||pixel>rect->right)return {};
  if(pixel-rect->left<=edge_tolerance)return {clip.id,TimelineHitPart::LeftEdge};
  if(rect->right-pixel<=edge_tolerance)return {clip.id,TimelineHitPart::RightEdge};
  return {clip.id,TimelineHitPart::Body};
 }
};
} // namespace mtb::sim_make
