// Edge cases of PhysicsBridge::sync_stage and advance_stage, the pickup side of
// the physics bridge. A pickup that shares its id with a character body must
// not jam the stage (before, adding it was refused every frame, so no pickup
// moved again) and must never take the character's body with it. A removal
// the provider refuses because it already lost the body is let go; one it
// refuses while still holding the body still fails the sync.
#include "../Source/Core/stage_physics_basic.hpp"
#include "../Source/Core/stage_objects.hpp"
#include <cstdint>
#include <cstdio>
#include <map>
#include <stdexcept>

using namespace mtb::stage;

namespace {
int failures=0;
void check(bool ok,const char* what){
 if(ok)return;
 ++failures;std::fprintf(stderr,"stage_physics_sync_edge: %s\n",what);
}
InteractiveObject pickup(std::uint64_t id,double x){
 InteractiveObject o;o.visual.id=id;o.visual.bounds={x,10,4,4};o.kind=ObjectKind::Pickup;return o;
}
// A map provider the test can reach into: lose a body behind the bridge's
// back, refuse or throw on removal, or throw on reads.
struct MapProvider {
 std::map<std::uint64_t,PhysicsBodyState> bodies;
 bool refuse_remove=false,throw_remove=false,throw_read=false;
 PhysicsCallbacks callbacks(){
  PhysicsCallbacks c;
  c.ready=[]{return true;};
  c.add_body=[this](const PhysicsBodyState& b){return bodies.emplace(b.object_id,b).second;};
  c.set_velocity=[this](std::uint64_t id,double vx,double vy){auto i=bodies.find(id);if(i==bodies.end())return false;i->second.vx=vx;i->second.vy=vy;return true;};
  c.set_position=[this](std::uint64_t id,double x,double y){auto i=bodies.find(id);if(i==bodies.end())return false;i->second.x=x;i->second.y=y;return true;};
  c.remove_body=[this](std::uint64_t id){
   if(throw_remove)throw std::runtime_error("remove");
   if(refuse_remove)return false;
   return bodies.erase(id)==1;
  };
  c.step=[this](double dt){for(auto& p:bodies){p.second.x+=p.second.vx*dt;p.second.y+=p.second.vy*dt;}return true;};
  c.read_body=[this](std::uint64_t id,PhysicsBodyState& out){
   if(throw_read)throw std::runtime_error("read");
   auto i=bodies.find(id);if(i==bodies.end())return false;out=i->second;return true;
  };
  c.clear=[this]{bodies.clear();};
  return c;
 }
};
}

int main(){
 const double dt=1.0/60.0;
 // 1. A pickup with a character's id stays put; the rest of the stage moves.
 {
  BasicPhysics basic;PhysicsBridge bridge;
  check(bridge.select(PhysicsProvider::External,basic.callbacks()),"select");
  check(bridge.register_character({5,100,200,0,0}),"register character 5");
  InteractiveStage stage;
  check(stage.add(pickup(5,10))&&stage.add(pickup(6,20))&&stage.set_motion(6,60,0)&&stage.set_motion(5,60,0),"stage setup");
  bool all=true;
  for(int i=0;i<30;++i)all=bridge.advance_stage(stage,dt)&&all;
  check(all,"a pickup sharing a character's id failed the stage step");
  check(stage.find(6)&&stage.find(6)->visual.bounds.x>49.9&&stage.find(6)->visual.bounds.x<50.1,"the other pickup did not move");
  check(stage.find(5)&&stage.find(5)->visual.bounds.x==10,"the clashing pickup was moved by the character's body");
  PhysicsBodyState c;
  check(bridge.read_character(5,c)&&c.x==100&&c.y==200,"the character body changed");
  // Collect the clashing pickup: the character body must survive.
  check(stage.remove(5)&&bridge.sync_stage(stage),"sync after collecting the clashing pickup");
  check(bridge.read_character(5,c)&&c.x==100,"collecting the clashing pickup removed the character body");
  check(basic.size()==2,"bodies after collecting: character and pickup 6");
  // Collecting the normal pickup removes its body as before.
  check(stage.remove(6)&&bridge.sync_stage(stage)&&basic.size()==1,"normal pickup body not removed");
 }
 // 2. A character registered after its id already moves as a pickup is refused,
 // as before, and the pickup keeps moving.
 {
  BasicPhysics basic;PhysicsBridge bridge;bridge.select(PhysicsProvider::External,basic.callbacks());
  InteractiveStage stage;stage.add(pickup(7,0));stage.set_motion(7,60,0);
  check(bridge.advance_stage(stage,dt),"first pickup step");
  check(!bridge.register_character({7,0,0,0,0}),"a character took a moving pickup's id");
  check(bridge.advance_stage(stage,dt)&&stage.find(7)->visual.bounds.x>1.99,"pickup stopped after a refused character");
 }
 // 3. The provider lost a body; removing its pickup is let go and the id can be reused.
 {
  MapProvider provider;PhysicsBridge bridge;bridge.select(PhysicsProvider::External,provider.callbacks());
  InteractiveStage stage;stage.add(pickup(2,0));stage.add(pickup(3,8));
  check(bridge.sync_stage(stage)&&provider.bodies.size()==2,"sync two pickups");
  provider.bodies.erase(2);provider.refuse_remove=true;
  check(stage.remove(2)&&bridge.sync_stage(stage),"a body the provider already lost jammed the sync");
  check(bridge.sync_stage(stage),"the next sync failed too");
  provider.refuse_remove=false;
  check(stage.add(pickup(2,40))&&bridge.sync_stage(stage)&&provider.bodies.count(2)==1,"a pickup reusing the dropped id was not added");
  check(bridge.advance_stage(stage,dt),"stage step after the lost body");
 }
 // 4. Refused or throwing removal while the provider still holds the body fails,
 // and keeps the body tracked so a later sync can remove it.
 {
  MapProvider provider;PhysicsBridge bridge;bridge.select(PhysicsProvider::External,provider.callbacks());
  InteractiveStage stage;stage.add(pickup(2,0));
  check(bridge.sync_stage(stage),"sync pickup");
  stage.remove(2);
  provider.refuse_remove=true;
  check(!bridge.sync_stage(stage),"a refused removal of a held body passed");
  provider.refuse_remove=false;provider.throw_remove=true;
  check(!bridge.sync_stage(stage),"a throwing removal of a held body passed");
  provider.throw_remove=false;provider.refuse_remove=true;provider.throw_read=true;
  check(!bridge.sync_stage(stage),"a refused removal with a throwing read passed");
  provider.refuse_remove=false;provider.throw_read=false;
  check(bridge.sync_stage(stage)&&provider.bodies.empty(),"the held body was not removed once the provider allowed it");
 }
 if(failures){std::fprintf(stderr,"stage_physics_sync_edge: %d failure(s)\n",failures);return 1;}
 std::puts("stage_physics_sync_edge: ok");
 return 0;
}
