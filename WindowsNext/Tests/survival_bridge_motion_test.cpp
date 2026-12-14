// Survival Horror movement through the MTBX physics bridge (provider MTBX1):
// on by default, identical paths to the built-in scene motion, follows
// teleports and respawns, and a bridge failure falls back instead of
// restarting the level.
#include "../Source/Core/survival_play.hpp"
#include <cassert>
#include <cmath>
#include <utility>
#include <vector>
using namespace mtb::survival;
static const double dt=1.0/60.0;
static double gap(const SurvivalPlay& a,const SurvivalPlay& b){
 return std::hypot(a.player().x-b.player().x,a.player().y-b.player().y)+std::abs(a.player().heading-b.player().heading);
}
int main(){
 // On by default, and again after a reset.
 SurvivalPlay game;
 assert(game.physics()==PhysicsProvider::MTBX1&&game.physics_fallbacks()==0);
 assert(game.reset()&&game.physics()==PhysicsProvider::MTBX1);

 // The bridge and the built-in motion walk the same path through the level:
 // both control styles, walls, the bookcase, the locked door and a gap.
 SurvivalPlay bridge,scene;
 assert(scene.motion_providers().select(PhysicsProvider::SceneFallback));
 struct Seg{SurvivalInput in;int frames;};
 const std::vector<Seg> script={
  {{0,1},90},{{1,0},40},{{0,1},200},{{0,-1},120},             // tank: walk, turn, into walls
  {{0,0,false,false,true},1},{{0,0},1},                        // swap to modern
  {{1,0},300},{{0,1},300},{{1,1},300},{{-1,0.4},200},{{0.6,-1},400},{{1,0},500}};
 double worst=0;
 for(const auto& s:script)for(int i=0;i<s.frames;++i){
  assert(bridge.update(dt,s.in)&&scene.update(dt,s.in));
  worst=std::max(worst,gap(bridge,scene));
 }
 assert(worst<1e-9);
 assert(bridge.physics()==PhysicsProvider::MTBX1&&bridge.physics_fallbacks()==0);
 // Walls still hold: nobody left the building.
 assert(bridge.player().x>=0.5-1e-9&&bridge.player().x<=SurvivalPlay::world_w-0.5-SurvivalPlay::size+1e-9);
 assert(bridge.player().y>=0.5-1e-9&&bridge.player().y<=SurvivalPlay::world_h-0.5-SurvivalPlay::size+1e-9);

 // A teleport is followed, not undone by the bridge's own idea of the body.
 SurvivalPlay t;
 assert(t.update(dt,{})&&t.update(dt,{}));
 t.teleport(5,5);
 assert(t.update(dt,{}));
 assert(std::abs(t.player().x-5)<1e-9&&std::abs(t.player().y-5)<1e-9);
 // The closed cellar door blocks through the bridge too.
 t.teleport(12,4.7);
 assert(t.update(dt,{0,0,false,false,true})&&t.update(dt,{}));   // modern controls
 for(int i=0;i<120;++i)assert(t.update(dt,{1,0}));
 assert(t.player().x<13&&t.physics()==PhysicsProvider::MTBX1);

 // Moving a SurvivalPlay keeps the bridge callback valid.
 SurvivalPlay moved=std::move(t);
 for(int i=0;i<30;++i)assert(moved.update(dt,{0,1}));
 assert(moved.physics()==PhysicsProvider::MTBX1&&moved.physics_fallbacks()==0);

 // If the physics provider refuses a step, that step finishes on the built-in
 // motion, the level carries on (no restart) and it stays on the fallback.
 SurvivalPlay f;
 int calls=0;
 assert(f.motion_providers().add(PhysicsProvider::MTBX2,
  [&](const ControlPolicy&,const CameraPolicy&,const ControlInput&,double,CharacterPose&,double,double,
      const std::vector<mtb::scene2d::Bounds>&){++calls;return false;}));
 assert(f.motion_providers().select(PhysicsProvider::MTBX2));
 assert(f.update(dt,{0,0,false,false,true})&&f.update(dt,{}));
 const double y0=f.player().y;
 for(int i=0;i<60;++i)assert(f.update(dt,{0,1}));
 assert(f.player().y>y0+1);                     // it kept moving
 assert(calls==1&&f.physics()==PhysicsProvider::SceneFallback&&f.physics_fallbacks()==1);
 assert(f.deaths()==0);
 // A new attempt goes back to the bridge.
 assert(f.reset()&&f.physics()==PhysicsProvider::MTBX1);
 return 0;
}
