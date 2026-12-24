#include "../Source/Core/transport_world.hpp"
#include <cmath>
#include <array>
#include <limits>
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
    // Compare all source/destination pairs against independent Floyd-Warshall
    // on a deterministic graph with ties, one-way edges and disconnected nodes.
    constexpr std::size_t n=32;
    constexpr unsigned inf=1000000;
    std::array<std::array<unsigned,n>,n> direct{}, shortest{};
    TransportWorld routing;
    for (std::size_t i=0;i<n;++i) {
        direct[i].fill(inf); direct[i][i]=0;
        if (!routing.add_node({1000+3*i,0,0,0})) return 23;
    }
    std::uint64_t road_id=1;
    for (std::size_t i=0;i<n;++i) for (std::size_t j=i+1;j<n;++j) {
        if (i>=28 || j>=28 || (i*17+j*13)%7>1) continue;
        const unsigned cost=1+static_cast<unsigned>((i*11+j*5)%9);
        const bool both=(i+j)%3==0;
        if (!routing.add_road({road_id++,1000+3*i,1000+3*j,double(cost),1,1,both})) return 24;
        direct[i][j]=cost;
        if (both) direct[j][i]=cost;
    }
    shortest=direct;
    for (std::size_t k=0;k<n;++k) for (std::size_t i=0;i<n;++i)
        for (std::size_t j=0;j<n;++j)
            shortest[i][j]=std::min(shortest[i][j],shortest[i][k]+shortest[k][j]);
    for (std::size_t i=0;i<n;++i) for (std::size_t j=0;j<n;++j) {
        std::vector<std::uint64_t> path{999};
        const bool found=routing.find_route(1000+3*i,1000+3*j,path);
        if (found!=(shortest[i][j]!=inf)) return 25;
        if (!found) { if (path!=std::vector<std::uint64_t>{999}) return 26; continue; }
        if (path.empty() || path.size()>n || path.front()!=1000+3*i || path.back()!=1000+3*j) return 27;
        unsigned cost=0;
        for (std::size_t k=1;k<path.size();++k) {
            const auto from=(path[k-1]-1000)/3, to=(path[k]-1000)/3;
            if (from>=n || to>=n || direct[from][to]==inf) return 28;
            cost+=direct[from][to];
        }
        if (cost!=shortest[i][j]) return 29;
    }
    TransportWorld ties;
    for (std::uint64_t id : {4ULL,3ULL,2ULL,1ULL,5ULL}) if (!ties.add_node({id,0,0,0})) return 30;
    if (!ties.add_road({1,1,3,1,1,1,false}) || !ties.add_road({2,3,4,1,1,1,false}) ||
        !ties.add_road({3,1,2,1,1,1,false}) || !ties.add_road({4,2,4,1,1,1,false}) ||
        !ties.add_road({5,1,5,(std::numeric_limits<double>::max)(),.5,1,false})) return 31;
    if (!ties.find_route(1,4,planned) || planned!=std::vector<std::uint64_t>{1,2,4}) return 32;
    if (ties.find_route(1,5,planned) || planned!=std::vector<std::uint64_t>{1,2,4}) return 33;
    if (!ties.add_road({6,4,5,1,1,1,false}) || !ties.find_route(1,5,planned) ||
        planned!=std::vector<std::uint64_t>{1,2,4,5}) return 34;
    return 0;
}
