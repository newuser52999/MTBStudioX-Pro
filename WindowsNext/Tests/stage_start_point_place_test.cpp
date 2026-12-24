// Placing start points in the Qt editor's Stage Studio: a start point that is
// dropped stands on the ground there, clear of walls, doors, breakables and
// hazards, and play begins exactly where it was put.
#include "../Source/AppShell/stage_object_editor.hpp"
#include "../Source/Core/stage_generation.hpp"
#include "../Source/Core/stage_play.hpp"
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>

using namespace mtb::app::stage_edit;
using mtb::stage::InteractiveStage;
using mtb::stage::ObjectKind;
using mtb::stage::StageCheckpointSystem;
using mtb::stage::StagePlay;

static constexpr double w=StagePlay::player_width,h=StagePlay::player_height;
static int failures=0;
static void expect(bool ok,const char* what){if(!ok){std::printf("FAILED: %s\n",what);++failures;}}
static bool stands(const InteractiveStage& s,double cx,double cy,double x,double feet){
 StartPlace p;
 const bool ok=stand_start_point(s,cx,cy,p,w,h)&&std::abs(p.x-x)<1e-9&&std::abs(p.y+h-feet)<1e-9;
 if(!ok)std::printf("  got x=%g feet=%g, wanted x=%g feet=%g\n",p.x,p.y+h,x,feet);
 return ok;
}
// The place passes the editor's check, and play begins there and stays there.
static bool plays(const InteractiveStage& s,const StartPlace& p,bool moving=false){
 StageCheckpointSystem points;
 if(!add_checkpoint(points,1,p.x,p.y)||!check_stage(s,points,w,h).playable())return false;
 StagePlay game;
 if(!game.load(s,points)||std::abs(game.player().x-p.x)>1e-6||std::abs(game.player().y-p.y)>1e-6)return false;
 if(moving)return true;
 for(int i=0;i<120;++i)if(!game.update(1.0/60,{}))return false;
 return game.deaths()==0&&game.player().grounded&&std::abs(game.player().y-p.y)<1e-6;
}

int main(){
 StartPlace p;
 {
  InteractiveStage s;
  expect(!stand_start_point(s,0,0,p,w,h),"an empty stage has nowhere to stand");
  expect(add_object(s,1,ObjectKind::Static,{0,300,600,40},0),"floor");
  expect(stands(s,100,50,88,300),"dropped in the air it lands on the floor");
  expect(stands(s,100,320,88,300),"dropped inside the floor it stands on top");
  expect(!stand_start_point(s,100,341,p,w,h),"nothing below the floor");
  expect(!stand_start_point(s,700,100,p,w,h),"nothing beside the floor");
  const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
  expect(!stand_start_point(s,nan,0,p,w,h)&&!stand_start_point(s,0,nan,p,w,h)&&!stand_start_point(s,0,-inf,p,w,h),"bad numbers are refused");
  // A one-way platform: above it, on it; below it, on the floor.
  expect(add_object(s,2,ObjectKind::Platform,{200,200,100,12},0),"platform");
  expect(stands(s,250,100,238,200),"above a platform it stands on the platform");
  expect(stands(s,250,240,238,300),"below a platform it stands on the floor");
  // Clear of a wall, on the side it was dropped, not up on the wall.
  expect(add_object(s,3,ObjectKind::Static,{400,0,20,300},0),"wall");
  expect(stands(s,395,250,376,300),"left of a wall");
  expect(stands(s,425,250,420,300),"right of a wall");
  // Inside a breakable, a closed door or a hazard there is no room.
  expect(add_object(s,4,ObjectKind::Destructible,{480,230,60,70},50),"crate");
  expect(!stand_start_point(s,510,290,p,w,h),"the middle of a wide crate is refused");
  expect(stand_start_point(s,484,290,p,w,h)&&p.x+w<=480&&plays(s,p),"the edge of a crate moves clear of it");
 }
 {
  InteractiveStage s;
  expect(add_object(s,1,ObjectKind::Static,{0,300,600,40},0)&&
         add_object(s,2,ObjectKind::Hazard,{100,284,100,16},25)&&
         add_object(s,3,ObjectKind::Door,{300,100,60,200},0),"hazard and door");
  expect(!stand_start_point(s,150,200,p,w,h),"not into a hazard");
  expect(!stand_start_point(s,330,200,p,w,h),"not into a closed door");
  expect(s.set_enabled(2,false)&&stands(s,150,200,138,300),"a hazard that is off does not matter");
  expect(s.set_enabled(1,false)&&!stand_start_point(s,50,200,p,w,h),"ground that is off is no ground");
 }
 {
  // On a lift, where the lift waits.
  InteractiveStage s;
  const LiftPath up{100,100};
  expect(add_object(s,1,ObjectKind::Platform,{100,300,120,12},60,&up),"lift");
  expect(stands(s,160,250,148,300)&&stand_start_point(s,160,250,p,w,h)&&plays(s,p,true),"on a lift");
 }
 {
  // A dip narrower than the player: across it, on the lower of its two edges
  // that has room.
  InteractiveStage s;
  expect(add_object(s,1,ObjectKind::Static,{0,300,100,100},0)&&
         add_object(s,2,ObjectKind::Static,{100,320,16,80},0)&&
         add_object(s,3,ObjectKind::Static,{116,300,100,100},0),"narrow dip");
  expect(stands(s,108,200,96,300),"stands across a narrow dip");
 }
 {
  // More start points: beside the newest, never on another, until it is full.
  InteractiveStage s;StageCheckpointSystem points;
  expect(add_object(s,1,ObjectKind::Static,{0,300,300,40},0),"short floor");
  expect(!next_start_place(s,points,p,w,h),"the first start point is not placed beside another");
  expect(add_checkpoint(points,1,120,300-h),"first");
  int added=0;
  while(added<50&&next_start_place(s,points,p,w,h)){
   for(const auto& other:points.snapshot())
    expect(!player_box(other.x,other.y,w,h).intersects(player_box(p.x,p.y,w,h)),"start points do not overlap");
   expect(plays(s,p),"every added start point can be played");
   if(!add_checkpoint(points,next_checkpoint_id(points),p.x,p.y))break;
   ++added;
  }
  expect(added>=4&&added<13,"a short floor fills up and then refuses");
  expect(points.active_id()==1,"play still begins at the first one");
 }
 {
  // A huge stage does not take long and does not loop for ever.
  InteractiveStage s;StageCheckpointSystem points;
  expect(add_object(s,1,ObjectKind::Static,{-90000,300,24,40},0)&&
         add_object(s,2,ObjectKind::Static,{90000,300,600,40},0)&&
         add_checkpoint(points,1,-90000,300-h),"far apart");
  expect(next_start_place(s,points,p,w,h)&&plays(s,p),"finds the far ground");
 }
 // Anywhere on 600 generated stages: whatever is accepted can be played, and
 // over the ground of a plain generated stage there is always a place.
 std::mt19937 random(7);
 int placed=0,refused=0;
 for(unsigned seed=1;seed<=600;++seed){
  mtb::stage::StageGenerationRequest r;
  r.preset=mtb::stage::GenerationPreset(seed%3);r.seed=seed;r.segments=24;
  r.segment_width=seed%4?64:16;r.ground_y=400;
  InteractiveStage s;
  if(!mtb::stage::generate_stage(r,s)){expect(false,"generated");continue;}
  if(seed%5==0){
   const double x=std::uniform_real_distribution<double>(0,r.segments*r.segment_width)(random);
   add_object(s,next_object_id(s),seed%2?ObjectKind::Hazard:ObjectKind::Destructible,{x,300,40,60},25);
  }
  for(int i=0;i<8;++i){
   const double x=std::uniform_real_distribution<double>(-40,r.segments*r.segment_width+40)(random);
   const double y=std::uniform_real_distribution<double>(0,500)(random);
   if(!stand_start_point(s,x,y,p,w,h)){
    ++refused;
    expect(seed%5==0||x<0||x>r.segments*r.segment_width||y>350,"refused over open ground");
    continue;
   }
   ++placed;
   expect(std::abs(p.x+w/2-x)<=w+1e-9,"lands under the pointer");
   if(!plays(s,p)){std::printf("seed %u x=%g y=%g -> %g,%g\n",seed,x,y,p.x,p.y);expect(false,"an accepted place can be played");}
  }
 }
 std::printf("start point placing: %d placed, %d refused, %d failures\n",placed,refused,failures);
 return failures?1:0;
}
