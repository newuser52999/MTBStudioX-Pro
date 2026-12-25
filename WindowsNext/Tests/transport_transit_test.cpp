#include "../Source/Core/transport_transit.hpp"
int main(){
 using namespace mtb::transport;
 TransportWorld world;
 if(!world.add_node({1,0,0,0})||!world.add_node({2,100,0,0})||!world.add_node({3,200,0,0}))return 1;
 if(!world.add_road({1,1,2,100,20,2,true})||!world.add_road({2,2,3,100,20,2,true}))return 2;
 TransitScheduler schedule;
 if(!schedule.add_line(world,{10,1,3,.5,0,15,40,true})||
    schedule.add_line(world,{10,1,3,1,0,15,40,true}))return 3;
 if(!schedule.advance(world,.25)||world.vehicles().size()!=1)return 4;
 if(!schedule.advance(world,.25)||world.vehicles().size()!=2)return 5;
 if(!schedule.set_enabled(10,false)||!schedule.advance(world,.25)||world.vehicles().size()!=2)return 6;
 if(!schedule.set_enabled(10,true)||!schedule.advance(world,.25)||world.vehicles().size()!=3)return 7;
 if(schedule.advance(world,-.1)||schedule.advance(world,.3))return 8;
 if(!schedule.set_enabled(10,false))return 9;
 for(int i=0;i<80;++i)if(!schedule.advance(world,.25))return 10;
 const auto before=world.vehicles().size();
 if(!schedule.set_enabled(10,true)||!schedule.advance(world,.25))return 11;
 if(world.vehicles().size()!=before+1)return 12;
 // Multiple departures share the same validated route.
 TransitScheduler batch;
 const auto count=world.vehicles().size();
 // Use a separate world to avoid scheduler-generated ID collisions.
 TransportWorld batch_world;
 if(!batch_world.add_node({1,0,0,0})||!batch_world.add_node({2,100,0,0})||
    !batch_world.add_road({1,1,2,100,20,2,true}))return 13;
 if(!batch.add_line(batch_world,{20,1,2,.125,0,15,40,true})||
    !batch.advance(batch_world,.25)||batch_world.vehicles().size()!=3)return 14;
 for(const auto& v:batch_world.vehicles())
  if(v.route!=std::vector<std::uint64_t>{1,2})return 15;
 if(world.vehicles().size()!=count)return 16;
 // A failed dispatch must leave both world and scheduler unchanged. (A gap
 // too short for the batch limit is now refused by add_line, see
 // transport_transit_backlog_test; a vehicle id already on the map fails here.)
 TransitScheduler overloaded;
 TransportWorld empty_world=batch_world;
 if(overloaded.add_line(empty_world,{21,1,2,.001,0,15,40,true}))return 17;
 if(!overloaded.add_line(empty_world,{21,1,2,.1,0,15,40,true}))return 17;
 TransportWorld rollback_world;
 if(!rollback_world.add_node({1,0,0,0})||!rollback_world.add_node({2,100,0,0})||
    !rollback_world.add_road({1,1,2,100,20,2,true})||
    !rollback_world.add_vehicle(1000000000ULL,{1,2},20,4))return 18;
 if(overloaded.advance(rollback_world,.25)||rollback_world.vehicles().size()!=1||
    overloaded.elapsed()!=0||overloaded.lines()[0].next_departure!=0)return 19;
 return 0;
}
