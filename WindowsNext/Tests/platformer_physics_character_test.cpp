#include <map>
#include <limits>
#include <cmath>
#include "../Source/Core/stage_physics_bridge.hpp"
struct FakePhysics {
 std::map<std::uint64_t,mtb::stage::PhysicsBodyState> bodies;
 bool fail_step=false;
 mtb::stage::PhysicsCallbacks callbacks() {
  mtb::stage::PhysicsCallbacks c;
  c.ready=[](){return true;};
  c.add_body=[this](const auto& b){return bodies.emplace(b.object_id,b).second;};
  c.set_velocity=[this](auto id,double x,double y){auto i=bodies.find(id);if(i==bodies.end())return false;i->second.vx=x;i->second.vy=y;return true;};
  c.set_position=[this](auto id,double x,double y){auto i=bodies.find(id);if(i==bodies.end())return false;i->second.x=x;i->second.y=y;return true;};
  c.remove_body=[this](auto id){return bodies.erase(id)==1;};
  c.step=[this](double dt){if(fail_step)return false;for(auto& p:bodies){p.second.x+=p.second.vx*dt;p.second.y+=p.second.vy*dt;}return true;};
  c.read_body=[this](auto id,auto& out){auto i=bodies.find(id);if(i==bodies.end())return false;out=i->second;return true;};
  c.clear=[this](){bodies.clear();};
  return c;
 }
};

#include "../Source/Core/platformer_physics_character.hpp"
int main(){
 using namespace mtb;
 FakePhysics provider;stage::PhysicsBridge bridge;
 if(!bridge.select(stage::PhysicsProvider::MTBX,provider.callbacks()))return 1;
 platformer::PhysicsCharacter player;player.motion().y=4.8;
 if(!player.attach(bridge,101,.5,5))return 2;
 stage::InteractiveStage world;stage::InteractiveObject floor;
 floor.visual.id=50;floor.visual.bounds={-100,10,200,10};floor.kind=stage::ObjectKind::Platform;
 if(!world.add(floor))return 3;
 if(!player.prepare(bridge,platformer::Tuning{},platformer::Input{},.1))return 4;
 if(!bridge.advance(.1))return 5;
 if(!player.resolve_after_world_step(bridge,world,.1))return 6;
 if(!player.motion().grounded||std::abs(player.motion().y-5)>1e-8||player.motion().vy!=0)return 7;
 if(!player.detach(bridge)||!provider.bodies.empty())return 8;

 // Invalid tuning and arithmetic overflow must leave movement state unchanged.
 platformer::Motion guarded;guarded.x=1.0;guarded.vx=2.0;guarded.grounded=true;
 const auto guarded_before=guarded;
 platformer::Tuning invalid_tuning;invalid_tuning.coyote_seconds=std::numeric_limits<double>::quiet_NaN();
 platformer::step(guarded,invalid_tuning,{},1.0/60.0);
 if(guarded.x!=guarded_before.x||guarded.vx!=guarded_before.vx||
    guarded.coyote_left!=guarded_before.coyote_left||guarded.grounded!=guarded_before.grounded)return 9;
 platformer::Motion overflow;overflow.x=std::numeric_limits<double>::max();
 overflow.vx=std::numeric_limits<double>::max();
 const auto overflow_before=overflow;
 platformer::step(overflow,platformer::Tuning{}, {},0.1);
 if(overflow.x!=overflow_before.x||overflow.vx!=overflow_before.vx)return 10;
 platformer::Motion invalid_state;invalid_state.vy=std::numeric_limits<double>::infinity();
 const auto invalid_before=invalid_state;
 platformer::step(invalid_state,platformer::Tuning{}, {},1.0/60.0);
 if(invalid_state.vy!=invalid_before.vy)return 11;


 // Cancelling a failed prepared frame restores timers, flags and provider velocity.
 platformer::PhysicsCharacter cancelled;cancelled.motion().x=2.0;cancelled.motion().y=3.0;
 cancelled.motion().vx=1.25;cancelled.motion().vy=-0.5;cancelled.motion().grounded=true;
 if(!cancelled.attach(bridge,202,.5,5))return 12;
 const auto original_motion=cancelled.motion();
 if(!cancelled.prepare(bridge,platformer::Tuning{},platformer::Input{1,true,false},.1))return 13;
 provider.fail_step=true;
 if(bridge.advance(.1))return 14;
 if(!cancelled.cancel(bridge))return 15;
 provider.fail_step=false;
 const auto restored=cancelled.motion();
 if(restored.x!=original_motion.x||restored.y!=original_motion.y||
    restored.vx!=original_motion.vx||restored.vy!=original_motion.vy||
    restored.grounded!=original_motion.grounded||
    restored.jump_buffer_left!=original_motion.jump_buffer_left)return 16;
 auto body=provider.bodies.at(202);
 if(body.x!=original_motion.x||body.y!=original_motion.y||
    body.vx!=original_motion.vx||body.vy!=original_motion.vy)return 17;
 if(!cancelled.detach(bridge))return 18;

 return 0;
}
