// StageCheckpointSystem::respawn is all or nothing: when the physics provider
// refuses the position, the speed or the read, the body and the health are
// left exactly as they were. Before, a refused speed left the body moved to
// the checkpoint, still moving, with the health not reset.
#include "../Source/Core/stage_checkpoint.hpp"
#include <cstdint>
#include <cstdio>
#include <map>
#include <random>

namespace {
using namespace mtb::stage;

struct Provider {
 std::map<std::uint64_t,PhysicsBodyState> bodies;
 bool refuse_position=false,refuse_velocity=false,refuse_read=false;
 int position_calls=0,velocity_calls=0,read_calls=0;
 PhysicsCallbacks callbacks(){
  PhysicsCallbacks c;
  c.ready=[]{return true;};
  c.add_body=[this](const PhysicsBodyState& b){return bodies.emplace(b.object_id,b).second;};
  c.set_velocity=[this](std::uint64_t id,double x,double y){
   ++velocity_calls;auto i=bodies.find(id);if(refuse_velocity||i==bodies.end())return false;
   i->second.vx=x;i->second.vy=y;return true;};
  c.set_position=[this](std::uint64_t id,double x,double y){
   ++position_calls;auto i=bodies.find(id);if(refuse_position||i==bodies.end())return false;
   i->second.x=x;i->second.y=y;return true;};
  c.remove_body=[this](std::uint64_t id){return bodies.erase(id)==1;};
  c.step=[](double){return true;};
  c.read_body=[this](std::uint64_t id,PhysicsBodyState& out){
   ++read_calls;auto i=bodies.find(id);if(refuse_read||i==bodies.end())return false;out=i->second;return true;};
  c.clear=[this]{bodies.clear();};
  return c;
 }
 void reset_counts(){position_calls=velocity_calls=read_calls=0;}
};

int failures=0;
void check(bool ok,int n){if(!ok){std::printf("check %d failed\n",n);++failures;}}

bool same(const PhysicsBodyState& a,const PhysicsBodyState& b){
 return a.object_id==b.object_id&&a.x==b.x&&a.y==b.y&&a.vx==b.vx&&a.vy==b.vy;
}
} // namespace

int main(){
 Provider p;PhysicsBridge physics;
 check(physics.select(PhysicsProvider::External,p.callbacks()),1);
 check(physics.register_character({7,300,40,12,-5}),2);
 StageCheckpointSystem points;
 check(points.add(1,10,20)&&points.add(2,50,60),3);

 // No active checkpoint: refused before any provider call.
 CharacterHealth health(100,0);
 check(health.apply_damage(100)&&!health.alive(),4);
 p.reset_counts();
 check(!points.respawn(physics,health,7),5);
 check(p.position_calls==0&&p.velocity_calls==0&&!health.alive(),6);
 check(points.activate(1),7);

 // Speed refused after the position was taken: old position comes back.
 const PhysicsBodyState start=p.bodies[7];
 p.refuse_velocity=true;
 check(!points.respawn(physics,health,7),8);
 check(same(p.bodies[7],start),9);
 check(!health.alive()&&health.current()==0,10);
 p.refuse_velocity=false;

 // Position refused: nothing changes and the speed is not touched.
 p.refuse_position=true;p.reset_counts();
 check(!points.respawn(physics,health,7),11);
 check(same(p.bodies[7],start)&&p.velocity_calls==0&&!health.alive(),12);
 p.refuse_position=false;

 // Read refused: refused before any change.
 p.refuse_read=true;p.reset_counts();
 check(!points.respawn(physics,health,7),13);
 check(p.position_calls==0&&p.velocity_calls==0&&same(p.bodies[7],start)&&!health.alive(),14);
 p.refuse_read=false;

 // A character the bridge does not know: no change at all.
 p.reset_counts();
 check(!points.respawn(physics,health,99),15);
 check(p.position_calls==0&&p.velocity_calls==0&&!health.alive(),16);

 // Everything accepted: at the checkpoint, still, full health.
 check(points.respawn(physics,health,7),17);
 check(p.bodies[7].x==10&&p.bodies[7].y==20&&p.bodies[7].vx==0&&p.bodies[7].vy==0,18);
 check(health.alive()&&health.current()==100,19);

 // Removing the active checkpoint: refused, nothing changes.
 check(points.activate(2)&&points.remove(2),20);
 p.bodies[7].vx=3;const PhysicsBodyState moving=p.bodies[7];
 check(health.apply_damage(30),21);
 check(!points.respawn(physics,health,7)&&same(p.bodies[7],moving)&&health.current()==70,22);

 // Random deaths, moves and respawns with a tenth of changes refused: every
 // success lands at the active checkpoint, still and healed; every refusal
 // leaves body and health as they were.
 std::mt19937 rng(20261224);
 std::uniform_real_distribution<double> pos(-500,500),unit(0,1);
 for(std::uint64_t id=10;id<20;++id)check(points.add(id,pos(rng),pos(rng)),23);
 check(points.activate(10),23);
 int successes=0,refusals=0;
 for(int i=0;i<3000;++i){
  p.bodies[7].x=pos(rng);p.bodies[7].y=pos(rng);p.bodies[7].vx=pos(rng);p.bodies[7].vy=pos(rng);
  if(unit(rng)<.5)check(health.apply_damage(unit(rng)*150),24);
  if(unit(rng)<.3)check(points.activate(10+std::uint64_t(unit(rng)*10)%10),25);
  p.refuse_position=unit(rng)<.1;p.refuse_velocity=unit(rng)<.1;p.refuse_read=unit(rng)<.1;
  const PhysicsBodyState before=p.bodies[7];
  const double hp=health.current();
  CheckpointState point;check(points.active(point),26);
  if(points.respawn(physics,health,7)){
   ++successes;
   check(!p.refuse_position&&!p.refuse_velocity&&!p.refuse_read,27);
   check(p.bodies[7].x==point.x&&p.bodies[7].y==point.y&&p.bodies[7].vx==0&&p.bodies[7].vy==0,28);
   check(health.current()==health.maximum(),29);
  }else{
   ++refusals;
   check(p.refuse_position||p.refuse_velocity||p.refuse_read,30);
   check(same(p.bodies[7],before)&&health.current()==hp,31);
  }
 }
 check(successes>2000&&refusals>500,32);
 physics.reset();
 if(failures)return 1;
 std::puts("stage_checkpoint_rollback_test passed");
 return 0;
}
