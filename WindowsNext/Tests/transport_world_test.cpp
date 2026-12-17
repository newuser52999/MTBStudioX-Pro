#include "../Source/Core/transport_world.hpp"
#include <cmath>
int main() {
    using namespace mtb::transport;
    TransportWorld world;
    if (!world.add_node({1,0,0,0}) || !world.add_node({2,100,0,0}) ||
        !world.add_node({3,200,0,0})) return 1;
    if (world.add_node({1,1,1,0})) return 2;
    if (!world.add_road({10,1,2,100,10,2,true}) ||
        !world.add_road({11,2,3,100,20,1,false})) return 3;
    if (world.add_road({10,3,1,10,10,1,false})) return 4;
    if (!world.add_zone({20,ZoneKind::Residential,0,0,50,50,120,200}) ||
        !world.add_zone({21,ZoneKind::Commercial,60,0,40,40,30,80})) return 5;
    if (world.set_zone_population(20,201) || !world.set_zone_population(20,150)) return 6;
    std::vector<std::uint64_t> planned;
    if (!world.find_route(1,3,planned) || planned!=std::vector<std::uint64_t>({1,2,3})) return 7;
    if (world.find_route(3,1,planned) || world.find_route(1,999,planned)) return 8;
    if (!world.add_vehicle(30,planned,15,40,12)) return 9;
    if (world.add_vehicle(31,{3,1},10,20)) return 8;
    if (world.set_passengers(30,41) || !world.set_passengers(30,25)) return 9;
    if (!world.advance(.25)) return 10;
    const auto& vehicle=world.vehicles().front();
    if (!(vehicle.x>0 && vehicle.x<100) || std::abs(vehicle.y)>1e-9) return 11;
    for (unsigned i=0;i<80;++i) if (!world.advance(.25)) return 12;
    const auto stats=world.stats();
    if (stats.nodes!=3 || stats.roads!=2 || stats.vehicles!=1 ||
        stats.population!=180 || stats.passenger_capacity!=40 ||
        stats.passengers!=25 || stats.active_vehicles!=0) return 13;
    if (world.advance(-.1) || world.advance(.3)) return 14;
    // Roads are found whatever order they were added in, and one-way stays one-way.
    TransportWorld grid;
    for (std::uint64_t id : {40,7,23,11,5}) if (!grid.add_node({id,double(id),0,0})) return 15;
    if (grid.add_node({23,0,0,0})) return 16;
    if (!grid.add_road({1,40,7,10,10,1,true}) || !grid.add_road({2,5,23,10,10,1,false}) ||
        !grid.add_road({3,23,11,10,10,1,true}) || !grid.add_road({4,23,5,20,10,1,false})) return 17;
    if (grid.add_road({5,7,40,10,10,1,false}) || grid.add_road({6,5,23,9,10,1,false}) ||
        grid.add_road({7,11,23,10,10,1,true}) || grid.add_road({1,5,7,10,10,1,true})) return 18;
    if (!grid.add_vehicle(1,{5,23,11,23,5},10,1) || !grid.add_vehicle(2,{7,40,7},10,1) ||
        grid.add_vehicle(3,{5,11},10,1) || grid.add_vehicle(3,{7,5},10,1)) return 19;
    TransportWorld copy=grid; // the index goes with a copy
    for (unsigned i=0;i<40;++i) if (!copy.advance(.25)) return 20;
    if (copy.vehicles()[0].active || copy.vehicles()[0].x!=5 || copy.vehicles()[1].x!=7 ||
        !grid.vehicles()[0].active) return 21;
    copy.remove_arrived(2,3);
    if (copy.vehicles().size()!=1 || copy.vehicles()[0].id!=1) return 22;
    return 0;
}
