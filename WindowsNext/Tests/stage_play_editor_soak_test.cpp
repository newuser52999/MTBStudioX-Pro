// Play mode over stages the editor would let the player start: random ground,
// one-way platforms, lifts, hazards, locked doors with their keys and
// breakables, every stage passed through the same check_stage the Play button
// runs. Random held input (move, jump, attack, shield, heal) and uneven frame
// times. Every update must succeed (a failed update restarts the stage in the
// window), the player must stay finite, and while the screen is not dark the
// player must never be inside ground, a closed door or an unbroken breakable:
// collision only pushes a body out of something it moved into, so a player
// once inside walks straight through it. Plus the two lift cases written out:
// a rider carried sideways into a wall is stopped by it, and a rider lifted
// into a ceiling is not pushed through it.
#include "../Source/AppShell/stage_object_editor.hpp"
#include "../Source/Core/stage_play.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

using namespace mtb::app::stage_edit;
using mtb::stage::InteractiveObject;
using mtb::stage::InteractiveStage;
using mtb::stage::ObjectKind;
using mtb::stage::PlayInput;
using mtb::stage::StageCheckpointSystem;
using mtb::stage::StagePlay;

static constexpr double pw=StagePlay::player_width, ph=StagePlay::player_height;

static int fail(int code,const char* what){std::printf("check %d failed: %s\n",code,what);return code;}

static InteractiveObject make(std::uint64_t id,ObjectKind kind,double x,double y,double w,double h){
 InteractiveObject o;o.visual.id=id;o.visual.bounds={x,y,w,h};o.kind=kind;
 if(kind==ObjectKind::Destructible)o.health=50;
 return o;
}

// What the player cannot be inside: the same list as check_stage's.
static bool blocking(const InteractiveStage& stage,const InteractiveObject& o){
 if(!o.enabled||!o.visual.collidable)return false;
 if(o.kind==ObjectKind::Door)return !stage.door_passable(o.visual.id);
 return o.kind==ObjectKind::Static||o.kind==ObjectKind::Destructible;
}
// Overlap deeper than rounding: resting against a wall is touching, not inside.
static bool inside(const mtb::scene2d::Bounds& a,const mtb::scene2d::Bounds& b){
 const double ox=(std::min)(a.x+a.width,b.x+b.width)-(std::max)(a.x,b.x);
 const double oy=(std::min)(a.y+a.height,b.y+b.height)-(std::max)(a.y,b.y);
 return ox>0.01&&oy>0.01;
}
static const InteractiveObject* embedded(const StagePlay& play){
 const mtb::scene2d::Bounds body{play.player().x,play.player().y,pw,ph};
 for(const auto& o:play.stage().objects())
  if(blocking(play.stage(),o)&&inside(body,o.visual.bounds))return &o;
 return nullptr;
}

// A random stage built the way the editor builds one; false if check_stage
// would refuse to play it.
static bool random_stage(std::mt19937& rng,InteractiveStage& stage,StageCheckpointSystem& points){
 auto U=[&](double a,double b){return std::uniform_real_distribution<double>(a,b)(rng);};
 stage=InteractiveStage{};points=StageCheckpointSystem{};
 if(!stage.add(make(1,ObjectKind::Static,0,320,1400,40)))return false;
 std::uint64_t id=2;
 std::vector<std::uint64_t> doors,pickups;
 const int count=4+static_cast<int>(rng()%14);
 for(int i=0;i<count;++i){
  const auto kind=static_cast<ObjectKind>(rng()%6);
  const double x=U(0,1300),y=U(40,300),w=U(8,180),h=kind==ObjectKind::Platform?U(8,16):U(8,90);
  if(!stage.add(make(id,kind,x,y,w,h)))continue;
  if(kind==ObjectKind::Platform&&rng()%2)
   stage.configure_platform(id,x,y,x+U(-200,200),y+U(-150,150),U(20,300),rng()%2);
  if(kind==ObjectKind::Hazard){
   if(rng()%2)stage.configure_hazard(id,U(1,300),U(.2,2),U(.2,2),U(0,1));
   else stage.configure_hazard(id,U(1,300),0,0);
  }
  if(kind==ObjectKind::Door)doors.push_back(id);
  if(kind==ObjectKind::Pickup)pickups.push_back(id);
  ++id;
 }
 for(auto door:doors)
  if(!pickups.empty()&&rng()%2)stage.configure_door(door,true,pickups[rng()%pickups.size()]);
 // Start points stand on ground or a platform, as the editor places them.
 const auto& all=stage.objects();
 const int wanted=1+static_cast<int>(rng()%3);
 for(int i=0,made=0;i<20&&made<wanted;++i){
  const auto& on=all[rng()%all.size()];
  if(on.kind!=ObjectKind::Static&&on.kind!=ObjectKind::Platform)continue;
  const double x=on.visual.bounds.x+U(0,(std::max)(0.0,on.visual.bounds.width-pw));
  if(points.add(100+made,x,on.visual.bounds.y-ph))++made;
 }
 if(!points.size())return false;
 if(rng()%2)points.activate(100+rng()%points.size());
 return check_stage(stage,points,pw,ph).playable();
}

static int lift_cases(){
 // A rider on a lift running sideways under a wall hanging down to just above
 // the lift is stopped by the wall and falls off; never carried into it.
 {
  InteractiveStage stage;StageCheckpointSystem points;
  if(!stage.add(make(1,ObjectKind::Static,0,320,1400,40))||
     !stage.add(make(2,ObjectKind::Platform,100,250,80,12))||
     !stage.configure_platform(2,100,250,600,250,120,true)||
     !stage.add(make(3,ObjectKind::Static,400,100,30,140))||
     !points.add(5,120,250-ph)||!points.activate(5))return fail(1,"sideways lift stage builds");
  if(!check_stage(stage,points,pw,ph).playable())return fail(2,"sideways lift stage passes the editor's check");
  StagePlay play;if(!play.load(stage,points))return fail(3,"sideways lift stage loads");
  bool rode=false;
  for(int f=0;f<600;++f){
   if(!play.update(1.0/60,{}))return fail(4,"sideways lift update");
   if(play.carrier()==2)rode=true;
   if(embedded(play))return fail(5,"sideways rider never inside the wall");
   if(play.player().x+pw>400.01&&play.player().y<240)return fail(6,"rider stays left of the wall while above the lift");
  }
  if(!rode)return fail(7,"the player rode the lift");
 }
 // A rider lifted towards a ceiling is not pushed up through it.
 {
  InteractiveStage stage;StageCheckpointSystem points;
  if(!stage.add(make(1,ObjectKind::Static,0,320,1400,40))||
     !stage.add(make(2,ObjectKind::Platform,100,250,80,12))||
     !stage.configure_platform(2,100,250,100,160,60,true)||
     !stage.add(make(3,ObjectKind::Static,60,100,200,20))||
     !points.add(5,120,250-ph)||!points.activate(5))return fail(8,"rising lift stage builds");
  if(!check_stage(stage,points,pw,ph).playable())return fail(9,"rising lift stage passes the editor's check");
  StagePlay play;if(!play.load(stage,points))return fail(10,"rising lift stage loads");
  for(int f=0;f<600;++f){
   if(!play.update(1.0/60,{}))return fail(11,"rising lift update");
   if(embedded(play))return fail(12,"rider never inside the ceiling");
   if(play.player().y<120-0.01)return fail(13,"rider never above the ceiling");
  }
 }
 return 0;
}

int main(){
 if(const int code=lift_cases())return code;
 unsigned played=0,rode=0,died=0,broke=0,opened=0;
 for(unsigned seed=1;played<400&&seed<5000;++seed){
  std::mt19937 rng(seed);
  InteractiveStage stage;StageCheckpointSystem points;
  if(!random_stage(rng,stage,points))continue;
  StagePlay play;
  if(!play.load(stage,points)){std::printf("seed %u\n",seed);return fail(20,"a stage the editor passes loads");}
  ++played;
  unsigned breakables=0,closed=0;
  for(const auto& o:stage.objects()){
   if(o.kind==ObjectKind::Destructible)++breakables;
   if(o.kind==ObjectKind::Door)++closed;
  }
  PlayInput input;
  bool carried=false;
  for(int frame=0;frame<3000;++frame){
   if(rng()%8==0)input.move=static_cast<int>(rng()%3)-1;
   input.jump=rng()%4==0;input.attack=rng()%5==0;
   input.shield=rng()%40==0;input.heal=rng()%40==0;
   const double dt=rng()%40==0?(rng()%150)/1000.0:1.0/60;
   if(!play.update(dt,input)){
    std::printf("seed %u frame %d at (%g, %g) deaths %u\n",seed,frame,play.player().x,play.player().y,play.deaths());
    return fail(21,"every update succeeds");
   }
   if(!std::isfinite(play.player().x)||!std::isfinite(play.player().y)||
      !std::isfinite(play.health().current()))return fail(22,"player stays finite");
   if(play.carrier())carried=true;
   if(play.fade()==0)
    if(const auto* wall=embedded(play)){
     std::printf("seed %u frame %d player (%g, %g) inside object %llu (%g, %g, %g, %g) carrier %llu\n",
      seed,frame,play.player().x,play.player().y,(unsigned long long)wall->visual.id,
      wall->visual.bounds.x,wall->visual.bounds.y,wall->visual.bounds.width,wall->visual.bounds.height,
      (unsigned long long)play.carrier());
     return fail(23,"never inside ground, a closed door or a breakable");
    }
  }
  rode+=carried;died+=play.deaths()>0;
  unsigned left=0,still_closed=0;
  for(const auto& o:play.stage().objects()){
   if(o.kind==ObjectKind::Destructible&&o.enabled)++left;
   if(o.kind==ObjectKind::Door&&!o.open)++still_closed;
  }
  broke+=left<breakables;opened+=still_closed<closed;
 }
 std::printf("played %u stages: rode a lift in %u, died in %u, broke a breakable in %u, opened a door in %u\n",
  played,rode,died,broke,opened);
 // The soak only means something if the random stages exercise these paths.
 if(played<400)return fail(24,"400 playable stages generated");
 if(!rode||!died||!broke||!opened)return fail(25,"lifts, deaths, breakables and doors all exercised");
 return 0;
}
