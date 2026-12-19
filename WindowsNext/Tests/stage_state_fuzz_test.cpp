// Randomised stage runtime save and load (stage_state.hpp, version 7 projects).
// stage_state_test pins one door, one hazard and three malformed files; this
// builds stages only through InteractiveStage's own calls (add, configure_*,
// damage, pickup, release, set_motion and the advance_* steps), so every
// stage is one the editor or play mode could have produced, then checks:
//  - round trip: save, load, save gives byte-identical text, and loading
//    restores every checkpoint and the active one;
//  - save leaves the caller's stream precision as it was;
//  - damaged files (a number replaced by a huge, negative, out-of-range or
//    non-numeric value, a token dropped, the file cut short) are either
//    refused, leaving the live stage and checkpoints untouched, or load a
//    stage the calls above could have produced: lift and door speeds, hazard
//    periods, thrown speed and impact damage inside the limits configure_*
//    and release enforce, a locked door with a key, at most one object
//    carried by each actor. Hazard damage may be any finite rate on purpose
//    (stage_play_hazard_test check 13: play mode caps a hit at full health);
//  - a loaded stage then runs 300 frames of lifts, doors, hazards and thrown
//    pickups with every step accepted and every position finite, and a
//    hazard hit, capped at full health as StagePlay does, is accepted by
//    CharacterHealth.
// Before, a damaged file could load a pickup thrown at 1.8e308 units/s whose
// later steps were refused (so every play frame failed), a lift with speed
// 1e300, a locked door with key 0 that could never open, and two pickups
// carried by one actor; and a lift whose path is too short to measure (even
// one set through configure_platform) went NaN on its first step.
#include "../Source/Core/stage_state.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iomanip>
#include <limits>
#include <map>
#include <random>
#include <sstream>
#include <string>
#include <vector>

using namespace mtb::stage;
using mtb::scene2d::Bounds;

namespace {
int failures=0;
void fail(int seed,const char* what){
 if(failures<20)std::printf("seed %d: %s\n",seed,what);
 ++failures;
}

double uniform(std::mt19937_64& rng,double lo,double hi){return std::uniform_real_distribution<double>(lo,hi)(rng);}
int pick(std::mt19937_64& rng,int n){return int(std::uniform_int_distribution<int>(0,n-1)(rng));}

// A stage built only through the public calls.
void build(std::mt19937_64& rng,InteractiveStage& stage,StageCheckpointSystem& points){
 const int count=1+pick(rng,24);
 std::vector<std::uint64_t> pickups;
 std::uint64_t next_id=1+std::uint64_t(pick(rng,50));
 for(int i=0;i<count;++i){
  InteractiveObject o;
  o.visual.id=next_id;next_id+=1+std::uint64_t(pick(rng,5));
  o.visual.bounds={uniform(rng,-5000,5000),uniform(rng,-5000,5000),uniform(rng,1,400),uniform(rng,1,400)};
  o.visual.layer=uniform(rng,0,1);
  o.visual.visible=pick(rng,4)!=0;o.visual.collidable=pick(rng,4)!=0;
  o.kind=static_cast<ObjectKind>(pick(rng,6));
  o.health=1+unsigned(pick(rng,200));
  if(!stage.add(o))continue;
  const auto id=o.visual.id;
  switch(o.kind){
   case ObjectKind::Platform:
    if(pick(rng,5))stage.configure_platform(id,o.visual.bounds.x,o.visual.bounds.y,
     o.visual.bounds.x+uniform(rng,-800,800)*double(pick(rng,3)),o.visual.bounds.y+uniform(rng,-800,800)*double(pick(rng,2)),
     pick(rng,6)?uniform(rng,1,400):uniform(rng,1,10000),pick(rng,2)!=0);
    break;
   case ObjectKind::Door:{
    const bool locked=pick(rng,2)!=0;
    stage.configure_door(id,locked,locked?1+std::uint64_t(pick(rng,200)):0,uniform(rng,.1,10));
    if(pick(rng,3)==0)stage.set_door_open(id,true);
    break;}
   case ObjectKind::Hazard:
    if(pick(rng,4)){
     const bool cycle=pick(rng,2)!=0;
     stage.configure_hazard(id,uniform(rng,0,pick(rng,4)?200:100000),cycle?uniform(rng,.01,3600):0,cycle?uniform(rng,.01,3600):0,uniform(rng,0,3600));
    }
    if(pick(rng,5)==0)stage.set_hazard_enabled(id,false);
    break;
   case ObjectKind::Pickup:
    pickups.push_back(id);
    if(pick(rng,3)==0)stage.set_impact_damage(id,1+unsigned(pick(rng,100000)));
    if(pick(rng,3)==0)stage.set_motion(id,uniform(rng,-10000,10000),uniform(rng,-10000,10000));
    break;
   case ObjectKind::Destructible:{
    bool destroyed=false;if(pick(rng,3)==0)stage.damage(id,1+unsigned(pick(rng,250)),destroyed);
    break;}
   default:
    if(pick(rng,6)==0)stage.set_enabled(id,false);
    break;
  }
 }
 // Actors carrying pickups, some thrown again.
 for(std::uint64_t actor=1;actor<=3&&!pickups.empty();++actor){
  const auto id=pickups[std::size_t(pick(rng,int(pickups.size())))];
  const auto* o=stage.find(id);if(!o)continue;
  if(stage.pickup(id,actor,o->visual.bounds)&&pick(rng,2))
   stage.release(actor,uniform(rng,-5000,5000),uniform(rng,-5000,5000),uniform(rng,-10000,10000),uniform(rng,-10000,10000));
 }
 const int frames=pick(rng,90);
 for(int f=0;f<frames;++f){
  const double dt=uniform(rng,0,.25);
  stage.snapshot_motion();stage.advance_pickups(dt);stage.advance_platforms(dt);stage.advance_doors(dt);stage.advance_hazards(dt);
  stage.resolve_projectile_impacts();
 }
 const int checkpoint_count=pick(rng,6);
 std::uint64_t cid=1+std::uint64_t(pick(rng,9));
 for(int i=0;i<checkpoint_count;++i){points.add(cid,uniform(rng,-5000,5000),uniform(rng,-5000,5000));cid+=1+std::uint64_t(pick(rng,3));}
 const auto snap=points.snapshot();
 if(!snap.empty()&&pick(rng,3))points.activate(snap[std::size_t(pick(rng,int(snap.size())))].id);
}

std::string save(const InteractiveStage& stage,const StageCheckpointSystem& points){
 std::ostringstream out;if(!save_stage_state(out,stage,points))return {};return out.str();
}

bool in(double v,double lo,double hi){return std::isfinite(v)&&v>=lo&&v<=hi;}

// What InteractiveStage's own calls can produce.
const char* not_makeable(const InteractiveStage& stage){
 std::map<std::uint64_t,int> carried;
 for(const auto& o:stage.objects()){
  const auto& b=o.visual.bounds;
  if(!o.visual.id||!b.valid()||b.width<=0||b.height<=0||!in(o.visual.layer,0,1))return "bounds, id or layer";
  if(static_cast<unsigned>(o.kind)>static_cast<unsigned>(ObjectKind::Hazard))return "kind";
  if(!o.health&&(o.kind!=ObjectKind::Destructible||o.enabled))return "zero health on something not broken";
  if(o.carrier&&++carried[o.carrier]>1)return "one actor carries two objects";
  if(!in(o.vx,-10000,10000)||!in(o.vy,-10000,10000))return "thrown speed outside release()'s limit";
  if(o.impact_damage<1||o.impact_damage>100000)return "impact damage outside set_impact_damage()'s limit";
  if(!std::isfinite(o.previous_x)||!std::isfinite(o.previous_y))return "previous position";
  if(!std::isfinite(o.start_x)||!std::isfinite(o.start_y)||!std::isfinite(o.end_x)||!std::isfinite(o.end_y))return "lift path";
  if(o.speed!=0&&!in(o.speed,0,10000))return "lift speed outside configure_platform()'s limit";
  if(!in(o.progress,0,2))return "lift progress";
  if(!in(o.door_speed,0,10)||o.door_speed<=0)return "door speed outside configure_door()'s limit";
  if(!in(o.door_progress,0,1))return "door progress";
  if(o.locked&&!o.required_key)return "locked door without a key";
  if(!std::isfinite(o.damage_per_second)||o.damage_per_second<0)return "hazard damage";
  if(!in(o.active_period,0,3600)||!in(o.inactive_period,0,3600))return "hazard period";
  if((o.active_period==0)!=(o.inactive_period==0))return "hazard with only one period";
  if(!in(o.phase,0,7200))return "hazard phase";
 }
 return nullptr;
}

// 300 frames of everything that moves; true when every step is accepted and
// everything stays finite.
const char* run(std::mt19937_64& rng,InteractiveStage& stage){
 CharacterHealth health(1e9,0);
 for(int f=0;f<300;++f){
  const double dt=pick(rng,4)?1.0/60.0:uniform(rng,0,.25);
  if(!stage.snapshot_motion()||!stage.advance_pickups(dt)||!stage.advance_platforms(dt)||!stage.advance_doors(dt)||!stage.advance_hazards(dt))return "a step was refused";
  stage.resolve_projectile_impacts();
  for(const auto& o:stage.objects()){
   if(!o.visual.bounds.valid())return "a position is no longer finite";
   if(!std::isfinite(o.progress)||!std::isfinite(o.phase)||!std::isfinite(o.door_progress))return "lift, door or hazard state is no longer finite";
   if(o.kind==ObjectKind::Hazard){
    const double hit=(std::min)(stage.hazard_damage(o.visual.id,o.visual.bounds,dt),health.maximum());
    if(!std::isfinite(hit)||!health.apply_damage(hit))return "hazard damage CharacterHealth refuses";
   }
  }
  if(pick(rng,20)==0)for(const auto& o:stage.objects())if(o.kind==ObjectKind::Door)stage.set_door_open(o.visual.id,pick(rng,2)!=0);
 }
 return nullptr;
}

std::vector<std::string> tokens(const std::string& text){
 std::istringstream in(text);std::vector<std::string> out;std::string t;while(in>>t)out.push_back(t);return out;
}

std::string join(const std::vector<std::string>& parts){
 std::string out;for(std::size_t i=0;i<parts.size();++i){out+=parts[i];out+=(i==0||i==3)?'\n':' ';}return out;
}

const char* replacements[]={"1e300","-1e300","1.7976931348623157e308","-1","0","2","11","3601","10001","100001","1e-300","nan","inf","-inf","x","4294967296","18446744073709551615","0.5","-0","7"};
}

int main(){
 // Caller's precision is left alone.
 {
  InteractiveStage stage;StageCheckpointSystem points;std::mt19937_64 rng(1);build(rng,stage,points);
  std::ostringstream out;out<<std::setprecision(3);
  if(!save_stage_state(out,stage,points)||out.precision()!=3){std::printf("save changed the stream precision to %d\n",int(out.precision()));return 1;}
 }

 // A lift whose path is too short to measure at this speed stays put instead
 // of going NaN (speed*dt/length overflowed to infinity; fmod(inf,2) is NaN).
 for(bool returning:{true,false}){
  InteractiveStage stage;InteractiveObject lift;lift.visual.id=5;lift.visual.bounds={0,0,64,16};lift.kind=ObjectKind::Platform;
  if(!stage.add(lift)||!stage.configure_platform(5,0,0,5e-320,0,10000,returning)){std::printf("lift setup\n");return 4;}
  for(int f=0;f<10;++f)if(!stage.advance_platforms(.25)){std::printf("tiny lift step refused\n");return 5;}
  const auto* o=stage.find(5);
  if(!o->visual.bounds.valid()||!std::isfinite(o->progress)||o->progress<0||o->progress>2){std::printf("tiny lift (returning %d) went to x %g, progress %g\n",int(returning),o->visual.bounds.x,o->progress);return 6;}
 }

 // Round trips.
 for(int seed=0;seed<400;++seed){
  std::mt19937_64 rng(std::uint64_t(seed)*7919+11);
  InteractiveStage stage;StageCheckpointSystem points;build(rng,stage,points);
  if(const char* why=not_makeable(stage)){fail(seed,why);fail(seed,"the generator made something the calls should not");continue;}
  const auto text=save(stage,points);if(text.empty()){fail(seed,"save refused");continue;}
  std::istringstream in(text);InteractiveStage loaded;StageCheckpointSystem loaded_points;
  if(!load_stage_state(in,loaded,loaded_points)){fail(seed,"load refused a saved stage");continue;}
  if(save(loaded,loaded_points)!=text)fail(seed,"save, load, save changed the text");
  if(loaded_points.active_id()!=points.active_id()||loaded_points.size()!=points.size())fail(seed,"checkpoints changed");
  if(const char* why=run(rng,loaded))fail(seed,why);
 }

 // Damaged files.
 int accepted=0,refused=0;
 for(int seed=0;seed<3000;++seed){
  std::mt19937_64 rng(std::uint64_t(seed)*104729+5);
  InteractiveStage stage;StageCheckpointSystem points;build(rng,stage,points);
  auto parts=tokens(save(stage,points));
  if(parts.size()<5)continue;
  const int edits=1+pick(rng,3);
  for(int e=0;e<edits;++e){
   const int how=pick(rng,10);
   const auto at=std::size_t(1+pick(rng,int(parts.size())-1));
   if(how<8)parts[at]=replacements[pick(rng,int(sizeof replacements/sizeof*replacements))];
   else if(how==8&&parts.size()>5)parts.erase(parts.begin()+std::ptrdiff_t(at));
   else parts.resize((std::max)(std::size_t(4),at));
  }
  const auto damaged=join(parts);

  InteractiveStage live;StageCheckpointSystem live_points;std::mt19937_64 rng2(std::uint64_t(seed)+99);build(rng2,live,live_points);
  const auto before=save(live,live_points);
  std::istringstream in(damaged);
  if(!load_stage_state(in,live,live_points)){
   ++refused;
   if(save(live,live_points)!=before)fail(seed,"a refused load changed the live stage");
   continue;
  }
  ++accepted;
  if(const char* why=not_makeable(live)){fail(seed,why);continue;}
  if(const char* why=run(rng,live))fail(seed,why);
 }
 std::printf("damaged files: %d loaded, %d refused\n",accepted,refused);
 if(accepted<50||refused<50){std::printf("mutation mix is off\n");return 3;}
 if(failures){std::printf("%d failures\n",failures);return 2;}
 std::printf("stage_state_fuzz_test passed\n");
 return 0;
}
