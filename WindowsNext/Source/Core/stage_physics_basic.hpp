#pragma once
#include "stage_physics_bridge.hpp"
#include <cmath>
#include <cstdint>
#include <map>

namespace mtb::stage {

// Built-in provider for PhysicsBridge. It only integrates velocity: character
// controllers apply their own gravity and PhysicsBridge resolves collisions.
// callbacks() refers to this object, so it must outlive the bridge's use of it.
class BasicPhysics {
    std::map<std::uint64_t,PhysicsBodyState> bodies_;
    static bool finite(double a,double b){return std::isfinite(a)&&std::isfinite(b);}
public:
    BasicPhysics()=default;
    BasicPhysics(const BasicPhysics&)=delete;
    BasicPhysics& operator=(const BasicPhysics&)=delete;
    std::size_t size()const{return bodies_.size();}
    PhysicsCallbacks callbacks() {
        PhysicsCallbacks c;
        c.ready=[](){return true;};
        c.add_body=[this](const PhysicsBodyState& b){
            if(!b.object_id||!finite(b.x,b.y)||!finite(b.vx,b.vy))return false;
            return bodies_.emplace(b.object_id,b).second;
        };
        c.set_velocity=[this](std::uint64_t id,double vx,double vy){
            auto i=bodies_.find(id);
            if(i==bodies_.end()||!finite(vx,vy))return false;
            i->second.vx=vx;i->second.vy=vy;return true;
        };
        c.set_position=[this](std::uint64_t id,double x,double y){
            auto i=bodies_.find(id);
            if(i==bodies_.end()||!finite(x,y))return false;
            i->second.x=x;i->second.y=y;return true;
        };
        c.remove_body=[this](std::uint64_t id){return bodies_.erase(id)==1;};
        c.step=[this](double dt){
            if(!std::isfinite(dt)||dt<0||dt>.25)return false;
            for(const auto& item:bodies_){
                const auto& b=item.second;
                if(!finite(b.x+b.vx*dt,b.y+b.vy*dt))return false;
            }
            for(auto& item:bodies_){auto& b=item.second;b.x+=b.vx*dt;b.y+=b.vy*dt;}
            return true;
        };
        c.read_body=[this](std::uint64_t id,PhysicsBodyState& out){
            auto i=bodies_.find(id);
            if(i==bodies_.end())return false;
            out=i->second;return true;
        };
        c.clear=[this](){bodies_.clear();};
        return c;
    }
};

} // namespace mtb::stage
