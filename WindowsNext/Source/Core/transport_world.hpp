#pragma once
// MTBStudioX Pro original transport/city simulation foundation.
// Renderer- and physics-provider-neutral; runtime integrations remain explicit.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstddef>
#include <utility>
#include <vector>
#include <queue>
#include <functional>
#include <unordered_map>
#include <limits>

namespace mtb::transport {

enum class ZoneKind { Residential, Commercial, Industrial, MixedUse };

struct CityNode {
    std::uint64_t id=0;
    double x=0, y=0;
    unsigned population=0;
};

struct Road {
    std::uint64_t id=0, from=0, to=0;
    double length=0, speed_limit=0;
    unsigned lanes=1;
    bool bidirectional=true;
};

struct Zone {
    std::uint64_t id=0;
    ZoneKind kind=ZoneKind::Residential;
    double x=0, y=0, width=0, height=0;
    unsigned population=0, capacity=0;
};

struct Vehicle {
    std::uint64_t id=0;
    std::vector<std::uint64_t> route;
    std::size_t segment=0;
    double segment_distance=0;
    double max_speed=0, x=0, y=0;
    unsigned passenger_capacity=0, passengers=0;
    bool active=true;
};

struct NetworkStats {
    std::size_t nodes=0, roads=0, vehicles=0, active_vehicles=0;
    std::uint64_t population=0, passenger_capacity=0, passengers=0;
};

class TransportWorld {
    std::vector<CityNode> nodes_;
    std::vector<Road> roads_;
    std::vector<Zone> zones_;
    std::vector<Vehicle> vehicles_;

    // Sorted lookups: every moving vehicle asks for its road and both ends each
    // frame. Plain vectors, because the city is copied once a frame. A two-way
    // road has an entry for each direction; add_road keeps them unique.
    struct NodeEntry { std::uint64_t id; std::size_t index; };
    struct RoadEntry { std::uint64_t from,to; std::size_t index; };
    std::vector<NodeEntry> node_index_;
    std::vector<RoadEntry> road_index_;

    auto node_place(std::uint64_t id) const {
        return std::lower_bound(node_index_.begin(),node_index_.end(),id,
            [](const NodeEntry& entry,std::uint64_t wanted){return entry.id<wanted;});
    }
    auto road_place(std::uint64_t from,std::uint64_t to) const {
        return std::lower_bound(road_index_.begin(),road_index_.end(),std::make_pair(from,to),
            [](const RoadEntry& entry,const std::pair<std::uint64_t,std::uint64_t>& wanted){
                return entry.from!=wanted.first?entry.from<wanted.first:entry.to<wanted.second;});
    }
    const CityNode* node(std::uint64_t id) const {
        const auto place=node_place(id);
        return place!=node_index_.end() && place->id==id?&nodes_[place->index]:nullptr;
    }
    const Road* road_between(std::uint64_t from,std::uint64_t to) const {
        const auto place=road_place(from,to);
        return place!=road_index_.end() && place->from==from && place->to==to?&roads_[place->index]:nullptr;
    }
    static bool finite_positive(double value) {
        return std::isfinite(value) && value>0;
    }
    bool route_valid(const std::vector<std::uint64_t>& route) const {
        if (route.size()<2) return false;
        for (std::size_t i=0;i<route.size();++i) {
            if (!node(route[i])) return false;
            if (i && !road_between(route[i-1],route[i])) return false;
        }
        return true;
    }
public:
    bool add_node(const CityNode& value) {
        if (!value.id || !std::isfinite(value.x) || !std::isfinite(value.y) ||
            node(value.id) || nodes_.size()>=100000) return false;
        nodes_.push_back(value);
        node_index_.insert(node_place(value.id),{value.id,nodes_.size()-1});
        return true;
    }
    bool add_road(const Road& value) {
        if (!value.id || value.from==value.to || !node(value.from) || !node(value.to) ||
            !finite_positive(value.length) || !finite_positive(value.speed_limit) ||
            !value.lanes || value.lanes>32 || roads_.size()>=500000) return false;
        // No second road for a direction that already has one.
        if (road_between(value.from,value.to) ||
            (value.bidirectional && road_between(value.to,value.from))) return false;
        for (const auto& existing : roads_) if (existing.id==value.id) return false;
        roads_.push_back(value);
        road_index_.insert(road_place(value.from,value.to),{value.from,value.to,roads_.size()-1});
        if (value.bidirectional)
            road_index_.insert(road_place(value.to,value.from),{value.to,value.from,roads_.size()-1});
        return true;
    }
    bool add_zone(const Zone& value) {
        if (!value.id || static_cast<unsigned>(value.kind)>static_cast<unsigned>(ZoneKind::MixedUse) ||
            !std::isfinite(value.x) || !std::isfinite(value.y) ||
            !finite_positive(value.width) || !finite_positive(value.height) ||
            value.population>value.capacity || zones_.size()>=100000) return false;
        for (const auto& existing : zones_) if (existing.id==value.id) return false;
        zones_.push_back(value);
        return true;
    }
    bool set_zone_population(std::uint64_t id,unsigned population) {
        for (auto& value : zones_) if (value.id==id) {
            if (population>value.capacity) return false;
            value.population=population;
            return true;
        }
        return false;
    }
    bool find_route(std::uint64_t start,std::uint64_t destination,
                    std::vector<std::uint64_t>& result) const {
        if (!node(start) || !node(destination)) return false;
        if (start==destination) { result={start}; return true; }
        std::unordered_map<std::uint64_t,std::vector<std::pair<std::uint64_t,double>>> graph;
        for (const auto& link:roads_) {
            const double cost=link.length/link.speed_limit;
            if (!std::isfinite(cost)) continue;
            graph[link.from].push_back({link.to,cost});
            if (link.bidirectional) graph[link.to].push_back({link.from,cost});
        }
        using QueueEntry=std::pair<double,std::uint64_t>;
        std::priority_queue<QueueEntry,std::vector<QueueEntry>,std::greater<QueueEntry>> pending;
        std::unordered_map<std::uint64_t,double> distance;
        std::unordered_map<std::uint64_t,std::uint64_t> previous;
        distance[start]=0;
        pending.push({0,start});
        while (!pending.empty()) {
            const auto current=pending.top(); pending.pop();
            const auto known=distance.find(current.second);
            if (known==distance.end() || current.first>known->second) continue;
            if (current.second==destination) break;
            const auto adjacent=graph.find(current.second);
            if (adjacent==graph.end()) continue;
            for (const auto& edge:adjacent->second) {
                const double candidate=current.first+edge.second;
                if (!std::isfinite(candidate)) continue;
                const auto old=distance.find(edge.first);
                if (old==distance.end() || candidate<old->second) {
                    distance[edge.first]=candidate;
                    previous[edge.first]=current.second;
                    pending.push({candidate,edge.first});
                }
            }
        }
        if (distance.find(destination)==distance.end()) return false;
        std::vector<std::uint64_t> route;
        for (auto cursor=destination;;) {
            route.push_back(cursor);
            if (cursor==start) break;
            const auto parent=previous.find(cursor);
            if (parent==previous.end()) return false;
            cursor=parent->second;
        }
        std::reverse(route.begin(),route.end());
        result=std::move(route);
        return true;
    }
    bool add_vehicle(std::uint64_t id,const std::vector<std::uint64_t>& route,
                     double max_speed,unsigned capacity,unsigned passengers=0) {
        if (!id || !finite_positive(max_speed) || !capacity || passengers>capacity ||
            !route_valid(route) || vehicles_.size()>=100000) return false;
        for (const auto& existing : vehicles_) if (existing.id==id) return false;
        const auto* start=node(route.front());
        vehicles_.push_back({id,route,0,0,max_speed,start->x,start->y,capacity,passengers,true});
        return true;
    }
    // Takes vehicles that have finished their route, with an id from first up to
    // but not including last, off the map.
    void remove_arrived(std::uint64_t first,std::uint64_t last) {
        vehicles_.erase(std::remove_if(vehicles_.begin(),vehicles_.end(),[=](const Vehicle& vehicle){
            return !vehicle.active && vehicle.id>=first && vehicle.id<last;}),vehicles_.end());
    }
    bool set_passengers(std::uint64_t id,unsigned passengers) {
        for (auto& value : vehicles_) if (value.id==id) {
            if (passengers>value.passenger_capacity) return false;
            value.passengers=passengers;
            return true;
        }
        return false;
    }
    bool advance(double seconds) {
        if (!std::isfinite(seconds) || seconds<0 || seconds>0.25) return false;
        for (auto& vehicle : vehicles_) {
            if (!vehicle.active || seconds==0) continue;
            double remaining_time=seconds;
            while (remaining_time>0 && vehicle.segment+1<vehicle.route.size()) {
                const auto from_id=vehicle.route[vehicle.segment];
                const auto to_id=vehicle.route[vehicle.segment+1];
                const auto* link=road_between(from_id,to_id);
                const auto* from=node(from_id);
                const auto* to=node(to_id);
                if (!link || !from || !to) return false;
                const double speed=std::min(vehicle.max_speed,link->speed_limit);
                const double available=link->length-vehicle.segment_distance;
                if (!finite_positive(available) || !finite_positive(speed)) return false;
                // Each pass either uses the rest of the frame or finishes the
                // road, so the loop ends after at most one pass per road. (It
                // used to subtract travel/speed from the time left: a speed so
                // small that speed*time rounds to zero never moved or spent
                // anything, and advance never returned.)
                const double reach=speed*remaining_time;
                if (reach<available) {
                    vehicle.segment_distance+=reach;
                    remaining_time=0;
                } else {
                    vehicle.segment_distance=link->length;
                    remaining_time-=available/speed;
                }
                const double ratio=std::clamp(vehicle.segment_distance/link->length,0.0,1.0);
                vehicle.x=from->x*(1.0-ratio)+to->x*ratio;
                vehicle.y=from->y*(1.0-ratio)+to->y*ratio;
                if (vehicle.segment_distance>=link->length) {
                    ++vehicle.segment;
                    vehicle.segment_distance=0;
                    if (vehicle.segment+1>=vehicle.route.size()) vehicle.active=false;
                }
            }
        }
        return true;
    }
    const std::vector<CityNode>& nodes() const { return nodes_; }
    const std::vector<Road>& roads() const { return roads_; }
    const std::vector<Zone>& zones() const { return zones_; }
    const std::vector<Vehicle>& vehicles() const { return vehicles_; }
    NetworkStats stats() const {
        NetworkStats result;
        result.nodes=nodes_.size(); result.roads=roads_.size(); result.vehicles=vehicles_.size();
        for (const auto& zone:zones_) result.population+=zone.population;
        for (const auto& vehicle:vehicles_) {
            result.passenger_capacity+=vehicle.passenger_capacity;
            result.passengers+=vehicle.passengers;
            if (vehicle.active) ++result.active_vehicles;
        }
        return result;
    }
};

} // namespace mtb::transport
