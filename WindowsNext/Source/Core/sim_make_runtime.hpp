#pragma once
#include "transport_economy.hpp"
#include "transport_transit.hpp"
#include <cmath>
#include <cstdint>

namespace mtb::transport {

// SIM MAKE's frame-level composition root. It owns one city world, its public
// transit timetable and its treasury, so callers do not accidentally tick
// separate systems at different rates.
class SimMakeRuntime {
 TransportWorld world_;
 TransitScheduler transit_;
 CityEconomy economy_;
 std::uint64_t day_=0;
public:
 TransportWorld& world(){return world_;}
 const TransportWorld& world()const{return world_;}
 TransitScheduler& transit(){return transit_;}
 const TransitScheduler& transit()const{return transit_;}
 CityEconomy& economy(){return economy_;}
 const CityEconomy& economy()const{return economy_;}
 std::uint64_t day()const{return day_;}

 bool advance_frame(double seconds) {
  if(!std::isfinite(seconds)||seconds<0||seconds>.25)return false;
  if(!transit_.advance(world_,seconds))return false;
  return world_.advance(seconds);
 }
 bool close_day(std::uint64_t taxpayers,std::uint64_t employed) {
  const auto stats=world_.stats();
  if(taxpayers>stats.population||employed>stats.population||
     day_==UINT64_MAX)return false;
  if(!economy_.advance_day(stats.population,taxpayers,employed))return false;
  ++day_;return true;
 }
};
} // namespace mtb::transport
