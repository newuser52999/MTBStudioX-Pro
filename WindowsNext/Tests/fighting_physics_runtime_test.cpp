#include <map>
#include <limits>
#include "../Source/Core/fighting_physics_runtime.hpp"
struct FakePhysics {
 std::map<std::uint64_t,mtb::stage::PhysicsBodyState> bodies;
 bool fail_velocity=false;
 mtb::stage::PhysicsCallbacks callbacks() {
  mtb::stage::PhysicsCallbacks c;
  c.ready=[](){return true;};
  c.add_body=[this](const auto& b){return bodies.emplace(b.object_id,b).second;};
  c.set_velocity=[this](auto id,double x,double y){if(fail_velocity)return false;auto i=bodies.find(id);if(i==bodies.end())return false;i->second.vx=x;i->second.vy=y;return true;};
  c.set_position=[this](auto id,double x,double y){auto i=bodies.find(id);if(i==bodies.end())return false;i->second.x=x;i->second.y=y;return true;};
  c.remove_body=[this](auto id){return bodies.erase(id)==1;};
  c.step=[this](double dt){for(auto& p:bodies){p.second.x+=p.second.vx*dt;p.second.y+=p.second.vy*dt;}return true;};
  c.read_body=[this](auto id,auto& out){auto i=bodies.find(id);if(i==bodies.end())return false;out=i->second;return true;};
  c.clear=[this](){bodies.clear();};return c;
 }
};
int main(){
 using namespace mtb;
 FakePhysics provider;stage::PhysicsBridge bridge;
 if(!bridge.select(stage::PhysicsProvider::MTBX,provider.callbacks()))return 1;
 fighting::FightingPhysicsRuntime combat;
 if(!combat.attach(bridge,1,301,{0,0,5,5})||!combat.attach(bridge,2,302,{20,0,5,5}))return 2;
 if(!combat.apply_hit_impulse(bridge,2,20,0,.5))return 3;
 const auto* impulse_target=combat.fighter(2);
 if(!impulse_target||impulse_target->vx!=10||impulse_target->grounded)return 7;
 // Same impulse produces half the delta-v at half the inverse mass.
 if(!combat.apply_hit_impulse(bridge,1,20,0,.25))return 8;
 if(combat.fighter(1)->vx!=5)return 9;
 if(combat.apply_hit_impulse(bridge,2,20,0,-1)||
    combat.apply_hit_impulse(bridge,2,std::numeric_limits<double>::quiet_NaN(),0,.5)||
    combat.apply_hit_impulse(bridge,2,std::numeric_limits<double>::max(),0,10000))return 10;
 if(combat.fighter(2)->vx!=10)return 11;
 // Provider rejection must not update the fighter's cached velocity.
 provider.fail_velocity=true;
 if(combat.apply_hit_impulse(bridge,2,5,0,.5)||combat.fighter(2)->vx!=10)return 12;
 provider.fail_velocity=false;
 if(!bridge.advance(.1)||!combat.resolve_after_world_step(bridge,stage::InteractiveStage{},2,.1))return 4;
 const auto* target=combat.fighter(2);
 if(!target||std::abs(target->bounds.x-21)>1e-8||target->vx!=10)return 5;
 if(!combat.detach(bridge,1)||!combat.detach(bridge,2)||!provider.bodies.empty())return 6;
 return 0;
}
