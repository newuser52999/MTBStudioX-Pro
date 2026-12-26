#pragma once
#include "transport_world.hpp"
#include <cmath>
#include <cstdint>
#include <vector>
#include <utility>

namespace mtb::transport {
struct TransitLine {
 std::uint64_t id=0,start_node=0,destination_node=0;
 double departure_interval=0,next_departure=0,max_speed=0;
 unsigned passenger_capacity=0;
 bool enabled=true;
};
class TransitScheduler {
 std::vector<TransitLine> lines_;
 static constexpr std::uint64_t first_vehicle_id_=1000000000ULL;
 std::uint64_t next_vehicle_id_=first_vehicle_id_;
 double elapsed_=0;
public:
 const std::vector<TransitLine>& lines()const{return lines_;}
 double elapsed()const{return elapsed_;}
 // Vehicles sent out so far, those that have arrived and gone included.
 std::uint64_t departures()const{return next_vehicle_id_-first_vehicle_id_;}
 // The shortest gap between departures: one bus a frame at 60 Hz. A longest
 // frame (0.25 s) then sends at most 16, the batch limit. Before, a shorter
 // gap was accepted but every later frame went over the limit and was
 // refused, so the whole city stopped moving for good.
 static constexpr double min_departure_interval=1.0/60.0;
 // A line whose first departure is already past starts now, as a line
 // switched back on does, instead of replaying the service it missed. Before,
 // a line added to a running city with the default first departure (0) owed
 // a bus for every gap since the start; more than 16 refused every frame.
 bool add_line(const TransportWorld& world,TransitLine line) {
  if(!line.id||!line.start_node||!line.destination_node||line.start_node==line.destination_node||
     !std::isfinite(line.departure_interval)||line.departure_interval<min_departure_interval||
     !std::isfinite(line.next_departure)||line.next_departure<0||
     !std::isfinite(line.max_speed)||line.max_speed<=0||!line.passenger_capacity)return false;
  std::vector<std::uint64_t> route;
  if(!world.find_route(line.start_node,line.destination_node,route))return false;
  for(const auto& existing:lines_)if(existing.id==line.id)return false;
  if(line.next_departure<elapsed_)line.next_departure=elapsed_;
  lines_.push_back(line);return true;
 }
 bool set_enabled(std::uint64_t id,bool enabled) {
  for(auto& line:lines_)if(line.id==id){
   // Resume at the current simulation time rather than replaying missed service.
   if(enabled&&!line.enabled&&line.next_departure<elapsed_)line.next_departure=elapsed_;
   line.enabled=enabled;return true;
  }
  return false;
 }
private:
 bool advance_transaction(TransportWorld& world,double seconds,bool move_vehicles) {
  if(!std::isfinite(seconds)||seconds<0||seconds>.25||!std::isfinite(elapsed_+seconds))return false;
  const double next_elapsed=elapsed_+seconds;
  auto next_lines=lines_;
  TransportWorld next_world=world;
  std::uint64_t next_id=next_vehicle_id_;
  // A vehicle that arrived in an earlier frame has been seen at its stop. Kept
  // for good, they would reach the vehicle limit and stop every line.
  next_world.remove_arrived(first_vehicle_id_,next_id);
  for(auto& line:next_lines) {
   if(!line.enabled)continue;
   unsigned dispatched=0;
   std::vector<std::uint64_t> route;
   while(next_elapsed+1e-9>=line.next_departure) {
    if(++dispatched>16||next_id==UINT64_MAX)return false;
    // Road topology is unchanged during this staged dispatch batch.
    if(dispatched==1&&!world.find_route(line.start_node,line.destination_node,route))return false;
    if(!next_world.add_vehicle(next_id++,route,line.max_speed,line.passenger_capacity,0))return false;
    line.next_departure+=line.departure_interval;
    if(!std::isfinite(line.next_departure))return false;
   }
  }
  if(move_vehicles&&!next_world.advance(seconds))return false;
  world=std::move(next_world);lines_=std::move(next_lines);next_vehicle_id_=next_id;elapsed_=next_elapsed;return true;
 }
public:
 bool advance(TransportWorld& world,double seconds) {
  return advance_transaction(world,seconds,false);
 }
 bool advance_frame(TransportWorld& world,double seconds) {
  return advance_transaction(world,seconds,true);
 }
};
} // namespace mtb::transport
