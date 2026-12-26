#include "../Source/Core/sim_make_runtime.hpp"
#include <cmath>
int main(){
 using namespace mtb::transport;
 SimMakeRuntime sim;
 auto& city=sim.world();
 if(!city.add_node({1,0,0,0})||!city.add_node({2,100,0,0})||
    !city.add_node({3,200,0,0}))return 1;
 if(!city.add_road({1,1,2,100,20,2,true})||
    !city.add_road({2,2,3,100,20,2,true}))return 2;
 if(!city.add_zone({10,ZoneKind::Residential,0,0,10,10,80,100})||
    !city.add_zone({11,ZoneKind::Commercial,20,0,10,10,20,50}))return 3;
 if(!sim.transit().add_line(city,{7,1,3,.5,0,15,40,true}))return 4;
 if(!sim.advance_frame(.25)||city.vehicles().size()!=1)return 5;
 if(city.vehicles()[0].x<=0.0)return 14; // Newly dispatched vehicle receives this frame's movement step.
 const double before_invalid_x=city.vehicles()[0].x;
 const double before_invalid_elapsed=sim.transit().elapsed();
 if(sim.advance_frame(.3)||city.vehicles()[0].x!=before_invalid_x||
    sim.transit().elapsed()!=before_invalid_elapsed)return 15;
 if(!sim.advance_frame(.25)||city.vehicles().size()!=2)return 6;
 if(!city.set_passengers(city.vehicles()[0].id,25))return 7;
 if(!sim.economy().set_tax_rate(.2)||!sim.economy().set_rates(10,2,1))return 8;
 if(!sim.close_day(50,40)||sim.day()!=1)return 9;
 const auto ledger=sim.economy().last_ledger();
 if(ledger.population!=100||std::abs(ledger.tax_revenue-100)>1e-8||
    std::abs(ledger.commercial_revenue-80)>1e-8||
    std::abs(ledger.service_cost-100)>1e-8||
    std::abs(ledger.net-80)>1e-8)return 10;
 if(sim.close_day(101,0)||sim.day()!=1)return 11;
 if(sim.advance_frame(-.1)||sim.advance_frame(.3))return 12;
 if(!sim.transit().set_enabled(7,false)||!sim.advance_frame(.25)||city.vehicles().size()!=2)return 13;
 // A frame whose dispatch fails is refused whole: no bus is added, none moves
 // and the timetable stays where it was. (A gap too short for one frame is now
 // refused by add_line; here the next bus id is already on the map.)
 if(sim.transit().add_line(city,{8,1,3,.001,0,15,40,true}))return 16;
 if(!city.add_vehicle(1000000000ULL+sim.transit().departures(),{1,2},20,4)||
    !sim.transit().add_line(city,{8,1,3,.5,0,15,40,true}))return 16;
 const auto parked=city.vehicles();
 const double elapsed=sim.transit().elapsed(),next=sim.transit().lines()[1].next_departure;
 if(sim.advance_frame(.25)||city.vehicles().size()!=parked.size()||sim.transit().elapsed()!=elapsed||
    sim.transit().lines()[1].next_departure!=next)return 17;
 for(std::size_t i=0;i<parked.size();++i)
  if(city.vehicles()[i].x!=parked[i].x||city.vehicles()[i].segment_distance!=parked[i].segment_distance)return 18;
 // Buses that have arrived leave the map the frame after, so a busy line never
 // fills it. A vehicle added by hand (5) is left where it stopped.
 {
  SimMakeRuntime busy;auto& town=busy.world();
  if(!town.add_node({1,0,0,0})||!town.add_node({2,10,0,0})||!town.add_road({1,1,2,10,20,1,false})||
     !town.add_vehicle(5,{1,2},20,4)||!busy.transit().add_line(town,{1,1,2,.25,0,20,40,true}))return 19;
  bool seen_at_stop=false;
  for(int i=0;i<2000;++i){
   if(!busy.advance_frame(.25))return 20;
   if(town.vehicles().size()>6)return 21;                  // four departures a second, half a second's drive
   for(const auto& bus:town.vehicles())if(bus.id!=5&&!bus.active&&bus.x==10)seen_at_stop=true;
  }
  if(busy.transit().departures()<2000||!seen_at_stop)return 22;
  if(town.vehicles().front().id!=5||town.vehicles().front().active)return 23;
 }
 return 0;
}
