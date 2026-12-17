#pragma once
#include <cstdint>
#include <limits>
namespace mtb::sim_make {
enum class TimelineSnapMode : std::uint8_t { Off,FixedInterval };
class MediaTimelineSnapGrid final {
 TimelineSnapMode mode_=TimelineSnapMode::FixedInterval;
 std::uint64_t interval_ms_=100U;
public:
 bool configure(TimelineSnapMode mode,std::uint64_t interval_ms) noexcept {
  if(mode==TimelineSnapMode::FixedInterval&&interval_ms==0U)return false;
  mode_=mode;interval_ms_=interval_ms;return true;
 }
 TimelineSnapMode mode()const noexcept{return mode_;}
 std::uint64_t interval_ms()const noexcept{return interval_ms_;}
 std::uint64_t snap(std::uint64_t value)const noexcept {
  if(mode_==TimelineSnapMode::Off||interval_ms_<=1U)return value;
  const auto remainder=value%interval_ms_;const auto lower=value-remainder;
  if(remainder>=interval_ms_-remainder&&lower<=(std::numeric_limits<std::uint64_t>::max)()-interval_ms_)return lower+interval_ms_;
  return lower;
 }
 std::uint64_t snap_delta(std::uint64_t origin,std::int64_t delta)const noexcept {
  std::uint64_t value=origin;
  if(delta<0){const auto amount=static_cast<std::uint64_t>(-(delta+1))+1U;if(amount>origin)return 0U;value=origin-amount;}
  else{const auto amount=static_cast<std::uint64_t>(delta);if(amount>(std::numeric_limits<std::uint64_t>::max)()-origin)return (std::numeric_limits<std::uint64_t>::max)();value=origin+amount;}
  return snap(value);
 }
};
}
