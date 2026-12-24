// TransportWorld against a plain reference model, on random cities.
// - find_route returns a drivable route whose travel time equals the best one
//   (Floyd-Warshall over the same roads), and finds a route exactly when one
//   exists, one-way roads included.
// - A vehicle's position at any time matches the reference: travel each road
//   at min(vehicle top speed, speed limit), in long double.
// - Splitting a frame in two, or into many small frames, lands in the same
//   place; arrival happens on time, exactly on the last node.
// - Refused frame times (NaN, negative, over 0.25 s) and zero move nothing.
// - Extreme but accepted speeds (subnormal, DBL_MAX) finish and stay finite.
#include "../Source/Core/transport_world.hpp"
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <random>
#include <vector>

using namespace mtb::transport;

namespace {
int failures=0;
void check(bool ok,int id,const char* what) {
    if (!ok) { if (++failures<=20) std::printf("check %d failed: %s\n",id,what); }
}

const Road* road_for(const TransportWorld& world,std::uint64_t from,std::uint64_t to) {
    for (const auto& road:world.roads())
        if ((road.from==from && road.to==to) || (road.bidirectional && road.from==to && road.to==from))
            return &road;
    return nullptr;
}
const CityNode& node_for(const TransportWorld& world,std::uint64_t id) {
    for (const auto& node:world.nodes()) if (node.id==id) return node;
    static CityNode none; return none;
}

struct Expected { long double x=0,y=0; bool active=true; long double arrival=0; };

// Where a vehicle that set off at time zero should be at time t.
Expected reference(const TransportWorld& world,const Vehicle& vehicle,long double t) {
    Expected result;
    long double clock=0;
    for (std::size_t i=1;i<vehicle.route.size();++i) {
        const Road* road=road_for(world,vehicle.route[i-1],vehicle.route[i]);
        const long double speed=std::min<long double>(vehicle.max_speed,road->speed_limit);
        const long double duration=road->length/speed;
        const auto& from=node_for(world,vehicle.route[i-1]);
        const auto& to=node_for(world,vehicle.route[i]);
        if (t<clock+duration) {
            const long double ratio=(t-clock)/duration;
            result.x=from.x*(1-ratio)+to.x*ratio;
            result.y=from.y*(1-ratio)+to.y*ratio;
            result.arrival=-1;
            return result;
        }
        clock+=duration;
    }
    const auto& last=node_for(world,vehicle.route.back());
    result.x=last.x; result.y=last.y; result.active=false; result.arrival=clock;
    return result;
}

long double total_time(const TransportWorld& world,const Vehicle& vehicle) {
    long double clock=0;
    for (std::size_t i=1;i<vehicle.route.size();++i) {
        const Road* road=road_for(world,vehicle.route[i-1],vehicle.route[i]);
        clock+=road->length/std::min<long double>(vehicle.max_speed,road->speed_limit);
    }
    return clock;
}

bool same_vehicles(const TransportWorld& a,const TransportWorld& b,double tolerance) {
    if (a.vehicles().size()!=b.vehicles().size()) return false;
    for (std::size_t i=0;i<a.vehicles().size();++i) {
        const auto& u=a.vehicles()[i]; const auto& v=b.vehicles()[i];
        if (u.active!=v.active || std::abs(u.x-v.x)>tolerance || std::abs(u.y-v.y)>tolerance) return false;
    }
    return true;
}

bool unchanged(const TransportWorld& a,const TransportWorld& b) {
    if (a.vehicles().size()!=b.vehicles().size()) return false;
    for (std::size_t i=0;i<a.vehicles().size();++i) {
        const auto& u=a.vehicles()[i]; const auto& v=b.vehicles()[i];
        if (u.active!=v.active || u.x!=v.x || u.y!=v.y || u.segment!=v.segment ||
            u.segment_distance!=v.segment_distance) return false;
    }
    return true;
}
} // namespace

int main() {
    std::mt19937_64 random(20261219);
    std::uniform_real_distribution<double> place(-1000,1000),length(0.01,100),limit(2,40),top(2,50),frame(0,0.25);
    std::size_t routes_checked=0,vehicles_checked=0,positions_checked=0;

    for (int city=0;city<120;++city) {
        TransportWorld world;
        const int count=2+int(random()%11);
        for (int i=1;i<=count;++i)
            check(world.add_node({std::uint64_t(i),place(random),place(random),0}),1,"node");
        std::uint64_t road_id=1;
        for (int k=0;k<count*2;++k) {
            const std::uint64_t from=1+random()%count,to=1+random()%count;
            world.add_road({road_id++,from,to,length(random),limit(random),1+unsigned(random()%3),bool(random()%2)});
        }
        // Best travel time between every pair, over the same roads.
        const double none=std::numeric_limits<double>::infinity();
        std::vector<std::vector<long double>> best(count+1,std::vector<long double>(count+1,none));
        for (int i=1;i<=count;++i) best[i][i]=0;
        for (const auto& road:world.roads()) {
            const long double cost=(long double)road.length/road.speed_limit;
            best[road.from][road.to]=std::min(best[road.from][road.to],cost);
            if (road.bidirectional) best[road.to][road.from]=std::min(best[road.to][road.from],cost);
        }
        for (int k=1;k<=count;++k) for (int i=1;i<=count;++i) for (int j=1;j<=count;++j)
            best[i][j]=std::min(best[i][j],best[i][k]+best[k][j]);

        std::uint64_t vehicle_id=1;
        for (int a=1;a<=count;++a) for (int b=1;b<=count;++b) {
            std::vector<std::uint64_t> route{999};
            const bool found=world.find_route(a,b,route);
            check(found==(best[a][b]!=none),2,"route found exactly when one exists");
            if (!found) { check(route==std::vector<std::uint64_t>{999},3,"no route leaves result alone"); continue; }
            ++routes_checked;
            check(route.front()==std::uint64_t(a) && route.back()==std::uint64_t(b),4,"route ends");
            long double cost=0; bool drivable=true;
            for (std::size_t i=1;i<route.size();++i) {
                const Road* road=road_for(world,route[i-1],route[i]);
                if (!road) { drivable=false; break; }
                cost+=(long double)road->length/road->speed_limit;
            }
            check(drivable,5,"every step of the route is a road in its direction");
            check(drivable && std::abs(double(cost-best[a][b]))<=1e-9*std::max(1.0,double(cost)),6,"route is a fastest one");
            if (a==b || !drivable) continue;
            check(world.add_vehicle(vehicle_id++,route,top(random),1+unsigned(random()%50)),7,"vehicle on a found route");
        }

        // Three copies: random frames, each frame halved, and 1/240 s frames.
        TransportWorld halves=world,fine=world;
        long double clock=0;
        long double longest=0;
        for (const auto& vehicle:world.vehicles()) longest=std::max(longest,total_time(world,vehicle));
        int frames=0;
        while (clock<longest+1 && frames<20000) {
            const double seconds=(random()%6==0)?0.25:frame(random);
            check(world.advance(seconds),8,"frame accepted");
            check(halves.advance(seconds/2) && halves.advance(seconds/2),9,"half frames accepted");
            clock+=seconds; ++frames;
            if (frames%7) continue;
            for (const auto& vehicle:world.vehicles()) {
                const Expected expected=reference(world,vehicle,clock);
                const double scale=1+std::abs(double(expected.x))+std::abs(double(expected.y));
                // Close to an arrival, rounding may put it either side.
                const long double arrival=total_time(world,vehicle);
                if (std::abs(double(arrival-clock))<1e-9*double(1+arrival)) continue;
                ++positions_checked;
                check(vehicle.active==expected.active,10,"active until the reference arrives");
                check(std::abs(vehicle.x-double(expected.x))<=1e-7*scale &&
                      std::abs(vehicle.y-double(expected.y))<=1e-7*scale,11,"position matches the reference");
                check(std::isfinite(vehicle.x) && std::isfinite(vehicle.y),12,"finite position");
            }
            check(same_vehicles(world,halves,1e-7*2000),13,"halved frames land in the same place");
        }
        for (long double t=0;t<clock;t+=1.0L/240) check(fine.advance(1.0/240),14,"fine frames accepted");
        for (const auto& vehicle:world.vehicles()) {
            ++vehicles_checked;
            const auto& last=node_for(world,vehicle.route.back());
            check(!vehicle.active && vehicle.x==last.x && vehicle.y==last.y &&
                  vehicle.segment+1==vehicle.route.size() && vehicle.segment_distance==0,15,"arrived exactly on the last node");
        }
        check(same_vehicles(world,fine,0),16,"1/240 s frames arrive in the same place");

        // Refused and zero frame times move nothing, mid-route included.
        TransportWorld moving=halves;
        TransportWorld before=moving;
        for (double bad:{std::nan(""),-0.01,0.2500001,std::numeric_limits<double>::infinity(),-std::numeric_limits<double>::infinity()})
            check(!moving.advance(bad),17,"bad frame time refused");
        check(moving.advance(0),18,"zero accepted");
        check(unchanged(before,moving),19,"refused and zero frames move nothing");
    }

    // Mid-route: refused frames leave a moving vehicle where it is.
    {
        TransportWorld world;
        world.add_node({1,0,0,0}); world.add_node({2,30,40,0}); world.add_node({3,30,0,0});
        world.add_road({1,1,2,50,10,1,true}); world.add_road({2,2,3,40,5,1,false});
        check(world.add_vehicle(1,{1,2,3},20,4),20,"vehicle");
        for (int i=0;i<12;++i) world.advance(0.25); // 3 s: 30 of 50 m along the first road
        TransportWorld before=world;
        check(!world.advance(std::nan("")) && !world.advance(-1) && world.advance(0),21,"bad frames refused");
        check(unchanged(before,world),22,"mid-route vehicle stays put");
        const auto& v=world.vehicles()[0];
        check(v.active && v.segment==0 && std::abs(v.segment_distance-30)<1e-12 &&
              std::abs(v.x-18)<1e-12 && std::abs(v.y-24)<1e-12,23,"3 s at 10 m/s on a 3-4-5 road");
        for (int i=0;i<28;++i) world.advance(0.25); // +7 s: 2 s finish road 1, 5 s at 5 m/s = 25 of 40 m
        check(v.active && v.segment==1 && std::abs(v.segment_distance-25)<1e-9 &&
              std::abs(v.x-30)<1e-12 && std::abs(v.y-15)<1e-9,24,"speed limit of the second road");
        for (int i=0;i<12;++i) world.advance(0.25);
        check(!v.active && v.x==30 && v.y==0,25,"arrives at 13 s");
    }

    // Accepted extremes finish and stay finite.
    {
        struct Case { double length,limit,top; int frames; bool arrives; };
        for (const Case& c:{Case{1e-300,DBL_TRUE_MIN*8,1,20,false},Case{1,1e-310,1,20,false},
                            Case{1,DBL_MAX,DBL_MAX,1,true},Case{DBL_MIN,1,1,1,true},
                            Case{1.0/3,1,1,61,true},Case{0.3,0.1,0.1,46,true}}) {
            TransportWorld world;
            world.add_node({1,0,0,0}); world.add_node({2,1,0,0}); world.add_node({3,2,0,0});
            check(world.add_road({1,1,2,c.length,c.limit,1,true}) && world.add_road({2,2,3,c.length,c.limit,1,true}),26,"extreme roads");
            check(world.add_vehicle(1,{1,2,3},c.top,1),27,"extreme vehicle");
            for (int i=0;i<c.frames;++i) check(world.advance(i%2?0.25:1.0/60),28,"extreme frame");
            const auto& v=world.vehicles()[0];
            check(std::isfinite(v.x) && std::isfinite(v.segment_distance) && v.x>=0 && v.x<=2,29,"finite, between the ends");
            check(v.active!=c.arrives,30,"arrives exactly when expected");
            if (c.arrives) check(v.x==2,31,"arrived on the last node");
        }
    }

    std::printf("transport_world_reference: %zu routes, %zu vehicles, %zu positions, %d failures\n",
                routes_checked,vehicles_checked,positions_checked,failures);
    return failures?1:0;
}
