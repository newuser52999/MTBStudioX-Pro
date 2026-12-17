#include <map>
#include <limits>
#include "../Source/Core/stage_physics_bridge.hpp"
struct FakePhysics {
 std::map<std::uint64_t,mtb::stage::PhysicsBodyState> bodies;
 mtb::stage::PhysicsCallbacks callbacks() {
  mtb::stage::PhysicsCallbacks c;
  c.ready=[](){return true;};
  c.add_body=[this](const auto& b){return bodies.emplace(b.object_id,b).second;};
  c.set_velocity=[this](auto id,double x,double y){auto i=bodies.find(id);if(i==bodies.end())return false;i->second.vx=x;i->second.vy=y;return true;};
  c.set_position=[this](auto id,double x,double y){auto i=bodies.find(id);if(i==bodies.end())return false;i->second.x=x;i->second.y=y;return true;};
  c.remove_body=[this](auto id){return bodies.erase(id)==1;};
  c.step=[this](double dt){for(auto& p:bodies){p.second.x+=p.second.vx*dt;p.second.y+=p.second.vy*dt;}return true;};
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
 platformer::Tuning invalid_tuning;invalid_tuning.gravity=std::numeric_limits<double>::quiet_NaN();
 const auto before_invalid=player.motion();
 if(player.prepare(bridge,invalid_tuning,platformer::Input{1,false,false},.1))return 9;
 if(player.motion().x!=before_invalid.x||player.motion().y!=before_invalid.y||
    player.motion().vx!=before_invalid.vx||player.motion().vy!=before_invalid.vy)return 10;
 if(!player.prepare(bridge,platformer::Tuning{},platformer::Input{},.1))return 4;
 if(!bridge.advance(.1))return 5;
 if(!player.resolve_after_world_step(bridge,world,.1))return 6;
 if(!player.motion().grounded||std::abs(player.motion().y-5)>1e-8||player.motion().vy!=0)return 7;
 if(!player.detach(bridge)||!provider.bodies.empty())return 8;
 return 0;
}
