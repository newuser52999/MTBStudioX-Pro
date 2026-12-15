#pragma once
#include "transport_economy.hpp"
#include "transport_transit.hpp"
#include "audio_gameplay_events.hpp"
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
 mtb::audio::GameplayAudioEvents* audio_events_=nullptr;
public:
 void set_audio_events(mtb::audio::GameplayAudioEvents* events){audio_events_=events;}
 void notify_construction(){if(audio_events_)audio_events_->sim_make_construction();}
 void notify_alert(){if(audio_events_)audio_events_->sim_make_alert();}
 void notify_station(){if(audio_events_)audio_events_->sim_make_station();}
 void notify_vehicle(){if(audio_events_)audio_events_->sim_make_vehicle();}
 void notify_budget_alert(){if(audio_events_)audio_events_->sim_make_budget_alert();}
 TransportWorld& world(){return world_;}
 const TransportWorld& world()const{return world_;}
 TransitScheduler& transit(){return transit_;}
 const TransitScheduler& transit()const{return transit_;}
 CityEconomy& economy(){return economy_;}
 const CityEconomy& economy()const{return economy_;}
 std::uint64_t day()const{return day_;}

 bool advance_frame(double seconds) {
  if(!std::isfinite(seconds)||seconds<0||seconds>.25)return false;
  // Advance copies first: a failure in either subsystem must not leave
  // transit departures committed while vehicle movement remains unadvanced.
  TransportWorld next_world=world_;
  TransitScheduler next_transit=transit_;
  const auto vehicles_before=next_world.stats().vehicles;
  if(!next_transit.advance(next_world,seconds))return false;
  if(!next_world.advance(seconds))return false;
  const bool dispatched=next_world.stats().vehicles>vehicles_before;
  world_=std::move(next_world);
  transit_=std::move(next_transit);
  if(dispatched&&audio_events_)audio_events_->sim_make_transit();
  return true;
 }
 bool close_day(std::uint64_t taxpayers,std::uint64_t employed) {
  const auto stats=world_.stats();
  if(taxpayers>stats.population||employed>stats.population||
     day_==UINT64_MAX)return false;
  if(!economy_.advance_day(stats.population,taxpayers,employed))return false;
  ++day_;if(audio_events_)audio_events_->sim_make_milestone();return true;
 }
};
} // namespace mtb::transport
