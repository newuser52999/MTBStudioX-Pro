#include "mtbx/character/stage_climbing.hpp"
#include <stage_physics_basic.hpp>
#include <iostream>

namespace {
using namespace mtbx::character;
using namespace mtb::stage;
using mtb::scene2d::Bounds;
#define CHECK(expr) do { if(!(expr)) { std::cerr<<__LINE__<<" "<<#expr<<"\n"; return false; } } while(false)
constexpr double dt=1.0/60;
bool close(double a,double b) { return std::abs(a-b)<1e-8; }
bool add(InteractiveStage& stage,std::uint64_t id,Bounds box,ObjectKind kind=ObjectKind::Static) {
 InteractiveObject item;
 item.visual.id=id;
 item.visual.bounds=box;
 item.kind=kind;
 return stage.add(item);
}

bool run(int direction) {
 const auto rig=mtbx::procgen::generate_humanoid_rig({}).rig;
 BasicPhysics provider;
 PhysicsBridge bridge;
 auto callbacks=provider.callbacks();
 bool refuse=false;
 callbacks.set_position=[&,write=callbacks.set_position](std::uint64_t id,double x,double y) {
  return !refuse&&write(id,x,y);
 };
 CHECK(bridge.select(PhysicsProvider::External,callbacks));
 InteractiveStage stage;
 CHECK(add(stage,1,{-15,0,30,1}));
 const double x=direction>0?0:-4;
 const Bounds wall{x,-1.2,4,1.2};
 CHECK(add(stage,2,wall,ObjectKind::Destructible));
 mtb::platformer::PhysicsCharacter actor;
 actor.motion().x=-direction*2.-.36;
 actor.motion().y=-2.3;
 CHECK(actor.attach(bridge,10,.72,2.1));
 const auto walk=[&](double move) {
  return actor.prepare(bridge,{}, {move,false,false},dt)&&bridge.advance(dt)&&
         actor.resolve_after_world_step(bridge,stage,dt);
 };
 StageClimb climb;
 const auto begin=[&](){return climb.begin(rig,bridge,stage,actor,direction,5);};
 const auto step=[&](){return climb.advance(rig,bridge,stage,actor);};
 CHECK(!begin()&&!step());
 for(int i=0;i<45;++i) CHECK(walk(direction));
 CHECK(actor.motion().grounded&&close(actor.motion().vx,0));
 CHECK(close(actor.motion().x+.36,-.36*direction));
 // Thin obstructions, closed doors, a shallow shelf and tall walls block the path.
 CHECK(add(stage,3,{-.5,-2.5,1,.01}));
 CHECK(!begin()&&stage.remove(3));
 CHECK(stage.remove(2));
 CHECK(add(stage,2,{direction>0?0:-.25,-1.2,.25,1.2}));
 CHECK(!begin()&&stage.remove(2));
 CHECK(add(stage,2,{x,-2,4,2}));
 CHECK(!begin()&&stage.remove(2));
 CHECK(add(stage,2,wall,ObjectKind::Destructible));
 CHECK(add(stage,4,{direction>0?.3:-.35,-2.4,.05,1.2},ObjectKind::Door));
 CHECK(!begin());
 CHECK(stage.set_door_open(4,true)&&stage.advance_doors(.25)&&stage.advance_doors(.25));
 CHECK(stage.door_passable(4));
 CHECK(add(stage,5,{-.6,-2.2,1.2,.2},ObjectKind::Hazard));
 CHECK(stage.configure_hazard(5,60,0,0));
 CHECK(begin()&&!begin()&&climb.ledge_id()==2);
 double damage=0;
 for(unsigned i=1;i<=StageClimb::ticks;++i) {
  CHECK(bridge.advance(dt));
  if(i==52) {
   const auto previous=actor.bounds();
   CHECK(stage.set_enabled(2,false)&&!step());
   CHECK(stage.set_enabled(2,true)&&stage.move(2,x,-1.1)&&!step());
   CHECK(stage.move(2,x,-1.2));
   CHECK(add(stage,6,{-.2,-2.6,.4,.1})&&!step()&&stage.remove(6));
   refuse=true;
   CHECK(!step());
   refuse=false;
   CHECK(close(actor.motion().y,previous.y));
  }
  if(!step()) { std::cerr<<"tick "<<i<<" direction "<<direction<<"\n"; return false; }
  CHECK(!actor.bounds().intersects(wall));
  const auto& contact=climb.contact();
  if(!contact.hazards.empty()) {
   CHECK(contact.hazards.size()==1&&contact.hazards.front()==5&&close(contact.hazard_damage,1));
   damage+=contact.hazard_damage;
  }
  if(i==78) CHECK(stage.set_hazard_enabled(5,false));
  if(i>78) CHECK(close(contact.hazard_damage,0));
  PhysicsBodyState body;
  CHECK(bridge.read_character(10,body));
  CHECK(close(body.x,actor.motion().x)&&close(body.y,actor.motion().y));
  CHECK(close(body.vx,0)&&close(body.vy,0));
 }
 CHECK(damage>0&&climb.frame().phase==ClimbPhase::Complete&&!climb.active()&&!step());
 CHECK(close(actor.motion().x+.36,climb.frame().motion.translation.z));
 CHECK(actor.motion().grounded&&close(actor.motion().y,-3.3));
 for(int i=0;i<10;++i) CHECK(walk(direction));
 CHECK(actor.motion().grounded&&direction*(actor.motion().x+.36)>.8);
 CHECK(stage.set_enabled(2,false));
 for(int i=0;i<40;++i) CHECK(walk(0));
 CHECK(actor.motion().grounded&&close(actor.motion().y,-2.1));
 CHECK(actor.detach(bridge)&&provider.size()==0);
 return true;
}
}
int main() { return run(1)&&run(-1)?0:1; }
