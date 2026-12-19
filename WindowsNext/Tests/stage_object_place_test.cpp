// Dragging, resizing and adding objects one at a time in the Qt editor's Stage
// Studio: place_object and free_place in AppShell/stage_object_editor.hpp. An
// accepted drop or resize brings no new problem, so a stage that could be
// played before still can, and play begins where it did.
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
static bool same(const InteractiveStage& a,const InteractiveStage& b){
 if(a.objects().size()!=b.objects().size())return false;
 for(std::size_t i=0;i<a.objects().size();++i){
  const auto& x=a.objects()[i];const auto& y=b.objects()[i];
  if(x.visual.id!=y.visual.id||x.kind!=y.kind||x.visual.bounds.x!=y.visual.bounds.x||x.visual.bounds.y!=y.visual.bounds.y||
     x.visual.bounds.width!=y.visual.bounds.width||x.visual.bounds.height!=y.visual.bounds.height||
     x.start_x!=y.start_x||x.end_x!=y.end_x||x.start_y!=y.start_y||x.end_y!=y.end_y)return false;
 }
 return true;
}
// Play loads, begins at the active start point and survives two seconds idle.
static bool plays(const InteractiveStage& s,const StageCheckpointSystem& points){
 if(!check_stage(s,points,w,h).playable())return false;
 StagePlay game;
 if(!game.load(s,points))return false;
 double x=0,y=0;
 for(const auto& p:points.snapshot())if(p.active){x=p.x;y=p.y;}
 if(std::abs(game.player().x-x)>1e-6||std::abs(game.player().y-y)>1e-6)return false;
 for(int i=0;i<120;++i)if(!game.update(1.0/60,{}))return false;
 return game.deaths()==0;
}

int main(){
 {
  // Floor 1, wall 2, platform 3, crate 4, hazard 5, door 6; start at x 100.
  InteractiveStage s;StageCheckpointSystem points;
  expect(add_object(s,1,ObjectKind::Static,{0,300,800,40},0)&&
         add_object(s,2,ObjectKind::Static,{600,200,20,100},0)&&
         add_object(s,3,ObjectKind::Platform,{200,200,100,12},0)&&
         add_object(s,4,ObjectKind::Destructible,{400,268,32,32},50)&&
         add_object(s,5,ObjectKind::Hazard,{460,288,32,12},25)&&
         add_object(s,6,ObjectKind::Door,{520,228,24,72},0)&&
         add_checkpoint(points,1,100,300-h),"stage");
  expect(plays(s,points),"the stage plays");
  const auto before=s;

  // Moving keeps size, id, list order and other settings.
  expect(place_object(s,points,4,700,268,32,32,w,h)==PlaceRefusal::None,"crate moves along the floor");
  expect(s.objects()[3].visual.id==4&&s.find(4)->visual.bounds.x==700&&s.find(4)->health==50,"crate kept its place in the list and its strength");
  expect(place_object(s,points,3,220,180,140,20,w,h)==PlaceRefusal::None,"platform moves and grows");
  expect(s.find(3)->visual.bounds.width==140&&s.find(3)->visual.bounds.height==20,"new size");
  expect(plays(s,points),"still plays");

  // Refusals leave everything as it was.
  auto kept=s;
  expect(place_object(s,points,99,0,0,10,10,w,h)==PlaceRefusal::NoObject,"no such object");
  expect(place_object(s,points,2,590,200,20,100,w,h)==PlaceRefusal::None&&place_object(s,points,2,600,200,20,100,w,h)==PlaceRefusal::None,"wall nudged and back");
  expect(place_object(s,points,2,300,250,20,100,w,h)==PlaceRefusal::OverlapsSolid,"wall into the floor");
  expect(place_object(s,points,3,0,290,100,12,w,h)==PlaceRefusal::OverlapsSolid,"platform into the floor");
  expect(place_object(s,points,4,100,268,32,32,w,h)==PlaceRefusal::CoversStartPoint,"crate onto the start point");
  expect(place_object(s,points,5,90,288,32,12,w,h)==PlaceRefusal::CoversStartPoint,"hazard onto the start point");
  expect(place_object(s,points,6,95,228,24,72,w,h)==PlaceRefusal::CoversStartPoint,"closed door onto the start point");
  expect(place_object(s,points,2,95,200,20,99,w,h)==PlaceRefusal::CoversStartPoint,"wall onto the start point");
  expect(place_object(s,points,1,900,300,800,40,w,h)==PlaceRefusal::LeavesStartPointFloating,"floor pulled from under the start point");
  expect(place_object(s,points,1,0,300,90,40,w,h)==PlaceRefusal::LeavesStartPointFloating,"floor shrunk from under the start point");
  expect(place_object(s,points,4,700,268,3,32,w,h)==PlaceRefusal::TooSmall&&place_object(s,points,4,700,268,32,0,w,h)==PlaceRefusal::TooSmall,"too small");
  expect(place_object(s,points,4,700,268,-32,32,w,h)==PlaceRefusal::TooSmall,"negative size");
  const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
  expect(place_object(s,points,4,nan,0,32,32,w,h)==PlaceRefusal::BadPlace&&place_object(s,points,4,0,inf,32,32,w,h)==PlaceRefusal::BadPlace&&
         place_object(s,points,4,0,0,inf,32,w,h)==PlaceRefusal::BadPlace&&place_object(s,points,4,200000,0,32,32,w,h)==PlaceRefusal::BadPlace,"bad numbers");
  expect(same(s,kept),"refusals changed nothing");

  // A pickup is not solid: it may sit in a wall, on the start point too.
  expect(add_object(s,7,ObjectKind::Pickup,{150,250,20,20},0),"pickup");
  expect(place_object(s,points,7,100,260,20,20,w,h)==PlaceRefusal::None,"pickup on the start point");
  // Off things do not count: a hazard that is off may lie on the start point.
  expect(s.set_enabled(5,false)&&place_object(s,points,5,100,288,32,12,w,h)==PlaceRefusal::None,"a hazard that is off");
  expect(s.set_enabled(5,true),"back on");  // the check is the editor's, at drop time
  expect(place_object(s,points,5,460,288,32,12,w,h)==PlaceRefusal::None,"hazard back");

  // Problems the stage already had elsewhere do not block an unrelated move.
  auto broken=before;StageCheckpointSystem two;
  expect(add_checkpoint(two,1,100,300-h)&&add_checkpoint(two,2,1000,100),"second start point in the air");
  expect(!check_stage(broken,two,w,h).playable(),"stage already has a floating start point");
  expect(place_object(broken,two,4,700,268,32,32,w,h)==PlaceRefusal::None,"unrelated move allowed");
 }
 {
  // A lift carries its path; dropped, it still rides between the same two points relative to itself.
  InteractiveStage s;StageCheckpointSystem points;
  const LiftPath up{100,100};
  expect(add_object(s,1,ObjectKind::Static,{-200,600,1200,40},0)&&
         add_object(s,2,ObjectKind::Platform,{100,300,120,12},60,&up)&&add_checkpoint(points,1,0,600-h),"lift");
  expect(place_object(s,points,2,400,280,160,12,w,h)==PlaceRefusal::None,"lift moved and widened");
  const auto* lift=s.find(2);
  expect(lift->start_x==400&&lift->start_y==280&&lift->end_x==400&&lift->end_y==80&&lift->speed==60,"path moved with it");
  expect(plays(s,points),"plays with the moved lift");
  // A start point standing on a platform: the platform may not leave.
  StageCheckpointSystem on;
  expect(add_checkpoint(on,1,450,280-h)&&check_stage(s,on,w,h).playable(),"start on the lift");
  expect(place_object(s,on,2,600,180,160,12,w,h)==PlaceRefusal::LeavesStartPointFloating,"lift pulled from under the start point");
 }
 {
  // free_place on a small stage: each kind gets the place it should.
  InteractiveStage s;StageCheckpointSystem points;
  expect(add_object(s,1,ObjectKind::Static,{0,300,640,40},0)&&add_checkpoint(points,1,40,300-h),"floor");
  mtb::scene2d::Bounds b;
  expect(free_place(s,points,ObjectKind::Static,300,b,w,h)&&b.x==640&&b.y==300&&b.width==128,"ground continues the floor");
  expect(free_place(s,points,ObjectKind::Door,52,b,w,h)&&b.y+b.height==300&&!b.intersects(player_box(40,300-h,w,h)),"door on the floor, clear of the start");
  expect(free_place(s,points,ObjectKind::Destructible,320,b,w,h)&&b.y+b.height==300&&std::abs(b.x+b.width/2-320)<=b.width,"breakable on the floor near x");
  expect(free_place(s,points,ObjectKind::Platform,320,b,w,h)&&b.y+b.height<300-h,"platform a jump above the floor");
  expect(free_place(s,points,ObjectKind::Pickup,320,b,w,h)&&b.y+b.height<300,"pickup above the floor");
  expect(!free_place(s,points,ObjectKind::Door,std::numeric_limits<double>::quiet_NaN(),b,w,h),"bad x");
  InteractiveStage empty;mtb::scene2d::Bounds g;
  expect(free_place(empty,points,ObjectKind::Static,0,g,w,h),"first ground on an empty stage");
  expect(!free_place(empty,points,ObjectKind::Door,0,g,w,h),"no door with no ground");
 }

 // 600 generated stages with a start point: random drops and resizes, then
 // added objects. Whatever is accepted keeps the stage playable; whatever is
 // refused changes nothing.
 std::mt19937 random(11);
 int accepted=0,refused=0,added=0,full=0,full_kind[6]={};
 for(unsigned seed=1;seed<=600;++seed){
  mtb::stage::StageGenerationRequest r;
  r.preset=mtb::stage::GenerationPreset(seed%3);r.seed=seed;r.segments=24;
  r.segment_width=seed%4?64:32;r.ground_y=400;
  InteractiveStage s;StageCheckpointSystem points;
  if(!mtb::stage::generate_stage(r,s)){expect(false,"generated");continue;}
  StagePlay start;
  if(!start.load(s,points)||!add_checkpoint(points,1,start.player().x,start.player().y)){expect(false,"start point");continue;}
  if(!plays(s,points)){expect(false,"generated stage plays");continue;}
  const double span=r.segments*r.segment_width;
  std::uniform_real_distribution<double> ux(-60,span+60),uy(100,500),usize(2,200);
  for(int i=0;i<10;++i){
   const auto& all=s.objects();
   const auto& o=all[random()%all.size()];
   const auto id=o.visual.id;
   double x=ux(random),y=uy(random),bw=o.visual.bounds.width,bh=o.visual.bounds.height;
   if(i%3==0){bw=usize(random);bh=usize(random);}
   if(i%3==1){x=o.visual.bounds.x+std::round(ux(random)/16-span/32);y=o.visual.bounds.y;}
   const auto kept=s;
   if(place_object(s,points,id,x,y,bw,bh,w,h)==PlaceRefusal::None){
    ++accepted;
    if(!plays(s,points)){std::printf("seed %u id %llu -> %g,%g %gx%g\n",seed,(unsigned long long)id,x,y,bw,bh);expect(false,"an accepted drop can be played");s=kept;}
   }else{++refused;expect(same(s,kept),"a refused drop changes nothing");}
  }
  for(const auto kind:{ObjectKind::Static,ObjectKind::Platform,ObjectKind::Door,ObjectKind::Destructible,ObjectKind::Hazard,ObjectKind::Pickup}){
   mtb::scene2d::Bounds b;
   if(!free_place(s,points,kind,ux(random),b,w,h)){++full;++full_kind[unsigned(kind)];continue;}
   if(!add_object(s,next_object_id(s),kind,b,default_detail(kind))){expect(false,"a free place can be added");continue;}
   ++added;
   if(!plays(s,points)){std::printf("seed %u kind %u at %g,%g\n",seed,unsigned(kind),b.x,b.y);expect(false,"an added object keeps the stage playable");}
  }
 }
 std::printf("drops accepted %d, refused %d; objects added %d, no room %d (by kind %d %d %d %d %d %d)\n",accepted,refused,added,full,
  full_kind[0],full_kind[1],full_kind[2],full_kind[3],full_kind[4],full_kind[5]);
 expect(accepted>1000&&refused>1000,"both outcomes are exercised");
 expect(added>3000&&full<200,"free places are found on nearly every stage");
 if(failures){std::printf("%d failures\n",failures);return 1;}
 std::puts("stage_object_place_test passed");
 return 0;
}
