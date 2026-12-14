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
 return 0;
}
