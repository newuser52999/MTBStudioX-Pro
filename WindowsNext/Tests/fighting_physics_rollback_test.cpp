// FightingPhysicsRuntime keeps its record of each fighter and the provider's
// body in step. place() and resolve_after_world_step() each make two provider
// changes (position, then velocity); when the provider takes the first and
// refuses the second, the call returns false and leaves both the body and the
// record as they were. Before this, the body was moved while the record kept
// the old bounds, so the next resolve swept from the wrong place.
//
// Also: 3,000 random hits, places, world steps and resolves against an arena
// with walls, through a provider that refuses a random tenth of its calls; on
// every true the record equals the body, on every false nothing changed, and
// a fighter that starts outside a wall never ends inside it.
#include "../Source/Core/fighting_physics_runtime.hpp"
#include "../Source/Core/stage_objects.hpp"
#include <cstdio>
#include <map>
#include <random>

namespace {
int failures=0,checks=0;
void check(bool ok,const char* what){
 ++checks;
 if(!ok){++failures;std::printf("check %d failed: %s\n",checks,what);}
}

// Integrates velocity like BasicPhysics; each set_position/set_velocity call
// can be told to fail (by its index from now, or at random).
struct FaultyPhysics {
 std::map<std::uint64_t,mtb::stage::PhysicsBodyState> bodies;
 int fail_set_at=-1;      // fail the n-th set_* call from now (0 = next)
 int sets_seen=0;
 double random_fail=0;    // chance any set_* call fails
 std::mt19937 rng{7};
 bool fail_now(){
  bool f=fail_set_at>=0&&sets_seen==fail_set_at;
  ++sets_seen;
  // Random refusals hit only the first two changes of a call, never the
  // put-back that follows (that is best effort and not under test here).
  if(random_fail>0&&sets_seen<=2&&std::uniform_real_distribution<double>(0,1)(rng)<random_fail)f=true;
  return f;
 }
 mtb::stage::PhysicsCallbacks callbacks(){
  mtb::stage::PhysicsCallbacks c;
  c.ready=[](){return true;};
  c.add_body=[this](const mtb::stage::PhysicsBodyState& b){return bodies.emplace(b.object_id,b).second;};
  c.set_velocity=[this](std::uint64_t id,double x,double y){
   auto i=bodies.find(id);if(i==bodies.end()||fail_now())return false;
   i->second.vx=x;i->second.vy=y;return true;};
  c.set_position=[this](std::uint64_t id,double x,double y){
   auto i=bodies.find(id);if(i==bodies.end()||fail_now())return false;
   i->second.x=x;i->second.y=y;return true;};
  c.remove_body=[this](std::uint64_t id){return bodies.erase(id)==1;};
  c.step=[this](double dt){for(auto& p:bodies){p.second.x+=p.second.vx*dt;p.second.y+=p.second.vy*dt;}return true;};
  c.read_body=[this](std::uint64_t id,mtb::stage::PhysicsBodyState& out){
   auto i=bodies.find(id);if(i==bodies.end())return false;out=i->second;return true;};
  c.clear=[this](){bodies.clear();};
  return c;
 }
};

bool same(const mtb::stage::PhysicsBodyState& a,const mtb::stage::PhysicsBodyState& b){
 return a.object_id==b.object_id&&a.x==b.x&&a.y==b.y&&a.vx==b.vx&&a.vy==b.vy;
}
bool same(const mtb::fighting::FighterBody& a,const mtb::fighting::FighterBody& b){
 return a.object_id==b.object_id&&a.bounds.x==b.bounds.x&&a.bounds.y==b.bounds.y&&
        a.bounds.width==b.bounds.width&&a.bounds.height==b.bounds.height&&
        a.vx==b.vx&&a.vy==b.vy&&a.grounded==b.grounded;
}
// The record and the body agree on where the fighter is and how it moves.
bool agrees(const FaultyPhysics& p,const mtb::fighting::FighterBody& f){
 auto i=p.bodies.find(f.object_id);
 return i!=p.bodies.end()&&i->second.x==f.bounds.x&&i->second.y==f.bounds.y&&
        i->second.vx==f.vx&&i->second.vy==f.vy;
}
// After a hit only the speed is new: a world step may have moved the body
// since the last resolve, and the next resolve brings the record up to it.
bool agrees_speed(const FaultyPhysics& p,const mtb::fighting::FighterBody& f){
 auto i=p.bodies.find(f.object_id);
 return i!=p.bodies.end()&&i->second.vx==f.vx&&i->second.vy==f.vy;
}

mtb::stage::InteractiveStage arena(){
 mtb::stage::InteractiveStage s;
 mtb::stage::InteractiveObject wall;wall.kind=mtb::stage::ObjectKind::Static;
 wall.visual.id=1;wall.visual.bounds={-1000,-1000,1000,3000};s.add(wall);   // left wall, x < 0
 wall.visual.id=2;wall.visual.bounds={400,-1000,1000,3000};s.add(wall);     // right wall, x >= 400
 wall.visual.id=3;wall.visual.bounds={-1000,200,3000,1000};s.add(wall);     // floor, y >= 200
 return s;
}
bool inside_wall(const mtb::scene2d::Bounds& b){
 // Strictly inside by more than rounding: the arena is the box [0,400) x (..,200).
 return b.x< -1e-9||b.x+b.width>400+1e-9||b.y+b.height>200+1e-9;
}
} // namespace

int main(){
 using namespace mtb;
 const auto stage=arena();

 // 1. place(): the provider takes the position and refuses the velocity.
 {
  FaultyPhysics provider;stage::PhysicsBridge bridge;
  check(bridge.select(stage::PhysicsProvider::MTBX,provider.callbacks()),"select");
  fighting::FightingPhysicsRuntime rt;
  check(rt.attach(bridge,1,11,{50,150,20,50}),"attach");
  check(rt.apply_hit_reaction(bridge,1,120,-30),"hit");
  const auto record=*rt.fighter(1);const auto body=provider.bodies.at(11);
  provider.sets_seen=0;provider.fail_set_at=1;                 // position ok, velocity refused
  check(!rt.place(bridge,1,{90,150,20,50}),"place refused when velocity is refused");
  check(same(*rt.fighter(1),record),"place: record unchanged");
  check(same(provider.bodies.at(11),body),"place: body back where it was");
  provider.sets_seen=0;provider.fail_set_at=0;                 // position refused
  check(!rt.place(bridge,1,{90,150,20,50}),"place refused when position is refused");
  check(same(*rt.fighter(1),record)&&same(provider.bodies.at(11),body),"place: nothing changed");
  provider.fail_set_at=-1;
  check(rt.place(bridge,1,{90,150,20,50}),"place works again");
  check(agrees(provider,*rt.fighter(1))&&rt.fighter(1)->bounds.x==90,"place: record and body agree");
 }

 // 2. resolve_after_world_step(): position taken, velocity refused.
 {
  FaultyPhysics provider;stage::PhysicsBridge bridge;
  check(bridge.select(stage::PhysicsProvider::MTBX,provider.callbacks()),"select 2");
  fighting::FightingPhysicsRuntime rt;
  check(rt.attach(bridge,2,22,{370,150,20,50}),"attach 2");
  check(rt.apply_hit_reaction(bridge,2,1200,0),"hit 2");         // 20 units into the right wall in one step
  check(bridge.advance(1.0/60),"advance");
  const auto record=*rt.fighter(2);const auto body=provider.bodies.at(22);
  check(body.x>record.bounds.x,"world step moved the body");
  provider.sets_seen=0;provider.fail_set_at=1;
  check(!rt.resolve_after_world_step(bridge,stage,2,1.0/60),"resolve refused");
  check(same(*rt.fighter(2),record),"resolve: record unchanged");
  check(same(provider.bodies.at(22),body),"resolve: body as the world step left it");
  provider.fail_set_at=-1;
  check(rt.resolve_after_world_step(bridge,stage,2,1.0/60),"resolve works again");
  const auto& f=*rt.fighter(2);
  check(agrees(provider,f),"resolve: record and body agree");
  check(f.bounds.x+f.bounds.width<=400+1e-9&&f.vx==0,"resolve: stopped at the wall, speed zeroed");
 }

 // 3. A refused read leaves place() untouched (it reads before changing).
 {
  FaultyPhysics provider;stage::PhysicsBridge bridge;
  auto callbacks=provider.callbacks();
  bool refuse_read=false;
  auto read=callbacks.read_body;
  callbacks.read_body=[&](std::uint64_t id,stage::PhysicsBodyState& out){return !refuse_read&&read(id,out);};
  check(bridge.select(stage::PhysicsProvider::MTBX,callbacks),"select 3");
  fighting::FightingPhysicsRuntime rt;
  check(rt.attach(bridge,1,31,{10,150,20,50}),"attach 3");
  const auto body=provider.bodies.at(31);const auto record=*rt.fighter(1);
  refuse_read=true;
  check(!rt.place(bridge,1,{60,150,20,50}),"place refused when the body cannot be read");
  check(same(provider.bodies.at(31),body)&&same(*rt.fighter(1),record),"place: nothing changed on a refused read");
 }

 // 4. Random sequence through a provider that refuses a tenth of its changes.
 {
  FaultyPhysics provider;provider.random_fail=.1;
  stage::PhysicsBridge bridge;
  check(bridge.select(stage::PhysicsProvider::MTBX,provider.callbacks()),"select 4");
  fighting::FightingPhysicsRuntime rt;
  provider.random_fail=0;
  check(rt.attach(bridge,1,41,{40,150,30,50})&&rt.attach(bridge,2,42,{300,150,30,50}),"attach 4");
  provider.random_fail=.1;
  std::mt19937 rng(2026);
  std::uniform_int_distribution<int> op(0,3),team(1,2);
  std::uniform_real_distribution<double> speed(-900,900),xs(0,370),dts(0,.05);
  int refused=0,done=0;bool agree=true,unchanged=true,in_wall=false;
  for(int n=0;n<3000;++n){
   const unsigned t=static_cast<unsigned>(team(rng));
   const auto record=*rt.fighter(t);
   const std::uint64_t id=record.object_id;
   const auto body=provider.bodies.at(id);
   bool ok=false,hit=false;
   provider.sets_seen=0;          // so only the first two changes of a call can be refused
   switch(op(rng)){
   case 0: ok=rt.apply_hit_reaction(bridge,t,speed(rng),speed(rng)*.2);hit=true;break;
   case 1: ok=rt.place(bridge,t,{xs(rng),150,30,50});break;
   case 2: ok=bridge.advance(dts(rng));
           if(ok){continue;}               // the world moved the bodies; the next resolve catches up
           break;
   default:ok=rt.resolve_after_world_step(bridge,stage,t,1.0/60);
           if(ok&&inside_wall(rt.fighter(t)->bounds))in_wall=true;
           break;
   }
   if(ok){++done;if(!(hit?agrees_speed(provider,*rt.fighter(t)):agrees(provider,*rt.fighter(t))))agree=false;}
   else{++refused;if(!same(*rt.fighter(t),record)||!same(provider.bodies.at(id),body))unchanged=false;}
  }
  check(done>1000&&refused>100,"random run exercised both outcomes");
  check(agree,"random run: every success leaves record and body agreeing");
  check(unchanged,"random run: every refusal changes nothing");
  check(!in_wall,"random run: a resolved fighter is never inside a wall");
 }

 // 5. Bad input changes nothing and makes no provider call.
 {
  FaultyPhysics provider;stage::PhysicsBridge bridge;
  check(bridge.select(stage::PhysicsProvider::MTBX,provider.callbacks()),"select 5");
  fighting::FightingPhysicsRuntime rt;
  check(rt.attach(bridge,1,51,{10,150,20,50}),"attach 5");
  provider.sets_seen=0;
  check(!rt.place(bridge,1,{0,0,0,50})&&!rt.place(bridge,3,{0,0,5,5})&&!rt.place(bridge,2,{0,0,5,5}),"bad place refused");
  check(!rt.resolve_after_world_step(bridge,stage,1,-1)&&!rt.resolve_after_world_step(bridge,stage,1,.5),"bad dt refused");
  check(provider.sets_seen==0,"no provider change on bad input");
 }

 std::printf("%d checks, %d failed\n",checks,failures);
 return failures?1:0;
}
