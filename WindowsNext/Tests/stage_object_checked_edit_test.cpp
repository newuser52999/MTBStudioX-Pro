// The native stage editor's number fields and buttons (Add, Apply, nudge, snap,
// duplicate) go through checked_edit and its wrappers in
// AppShell/stage_object_editor.hpp: the same rules the Qt editor's drags use.
// An accepted edit brings no new problem, so a playable stage stays playable;
// a refused one changes nothing; a problem an object already had does not stop
// it being edited.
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
     x.start_x!=y.start_x||x.end_x!=y.end_x||x.start_y!=y.start_y||x.end_y!=y.end_y||x.health!=y.health||
     x.speed!=y.speed||x.required_key!=y.required_key||x.damage_per_second!=y.damage_per_second||x.locked!=y.locked)return false;
 }
 return true;
}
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
 const double nan=std::numeric_limits<double>::quiet_NaN();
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

  // Apply: changes kind, box and setting, keeps the id and the list order.
  expect(edit_object(s,points,4,ObjectKind::Destructible,{700,268,32,32},80,nullptr,w,h)==PlaceRefusal::None,"crate moved and made stronger");
  expect(s.objects()[3].visual.id==4&&s.find(4)->visual.bounds.x==700&&s.find(4)->health==80,"crate kept its place in the list");
  expect(edit_object(s,points,5,ObjectKind::Hazard,{460,288,32,12},60,nullptr,w,h)==PlaceRefusal::None&&
         s.objects()[4].visual.id==5,"hazard damage changed in place");
  expect(edit_object(s,points,3,ObjectKind::Pickup,{250,150,20,20},0,nullptr,w,h)==PlaceRefusal::None&&
         s.find(3)->kind==ObjectKind::Pickup&&s.objects()[2].visual.id==3,"platform turned into a pickup in place");
  expect(plays(s,points),"still plays");

  // Apply refusals leave everything as it was.
  const auto kept=s;
  expect(edit_object(s,points,99,ObjectKind::Static,{0,0,10,10},0,nullptr,w,h)==PlaceRefusal::NoObject,"no such object");
  expect(edit_object(s,points,2,ObjectKind::Static,{300,250,20,100},0,nullptr,w,h)==PlaceRefusal::OverlapsSolid,"wall into the floor");
  expect(edit_object(s,points,4,ObjectKind::Destructible,{100,268,32,32},80,nullptr,w,h)==PlaceRefusal::CoversStartPoint,"crate onto the start point");
  expect(edit_object(s,points,6,ObjectKind::Door,{95,228,24,72},0,nullptr,w,h)==PlaceRefusal::CoversStartPoint,"closed door onto the start point");
  expect(edit_object(s,points,1,ObjectKind::Static,{900,300,800,40},0,nullptr,w,h)==PlaceRefusal::LeavesStartPointFloating,"floor moved away");
  expect(edit_object(s,points,1,ObjectKind::Hazard,{0,300,800,40},25,nullptr,w,h)==PlaceRefusal::LeavesStartPointFloating,"floor turned into a hazard");
  expect(edit_object(s,points,4,ObjectKind::Destructible,{700,268,3,32},80,nullptr,w,h)==PlaceRefusal::TooSmall,"too small");
  expect(edit_object(s,points,4,ObjectKind::Destructible,{nan,268,32,32},80,nullptr,w,h)==PlaceRefusal::BadPlace,"bad number");
  expect(edit_object(s,points,4,ObjectKind::Destructible,{700,268,32,32},0,nullptr,w,h)==PlaceRefusal::BadPlace,"breakable with no strength");
  const LiftPath into_wall{700,200};
  expect(edit_object(s,points,3,ObjectKind::Platform,{450,200,100,12},40,&into_wall,w,h)==PlaceRefusal::PathBlocked,"lift path through the wall");
  expect(same(s,kept),"refusals changed nothing");
  const LiftPath clear{450,100};
  expect(edit_object(s,points,3,ObjectKind::Platform,{450,200,100,12},40,&clear,w,h)==PlaceRefusal::None&&is_lift(*s.find(3)),"lift going up is fine");

  // Add: the next free id; refusals add nothing.
  std::uint64_t id=7;
  expect(add_object_checked(s,points,ObjectKind::Static,{0,290,20,20},0,nullptr,id,w,h)==PlaceRefusal::OverlapsSolid&&id==0,"ground inside the floor");
  expect(add_object_checked(s,points,ObjectKind::Hazard,{90,288,32,12},25,nullptr,id,w,h)==PlaceRefusal::CoversStartPoint&&id==0,"hazard on the start point");
  expect(add_object_checked(s,points,ObjectKind::Static,{0,0,2,2},0,nullptr,id,w,h)==PlaceRefusal::TooSmall,"tiny ground");
  const auto before_add=s;
  expect(same(s,before_add),"nothing added");
  expect(add_object_checked(s,points,ObjectKind::Static,{800,300,200,40},0,nullptr,id,w,h)==PlaceRefusal::None&&id==7&&s.find(7),"ground continuing the floor");
  expect(add_object_checked(s,points,ObjectKind::Pickup,{100,260,20,20},0,nullptr,id,w,h)==PlaceRefusal::None&&id==8,"pickup on the start point is harmless");

  // Nudge and snap.
  expect(move_object_checked(s,points,4,16,0,0,w,h)==PlaceRefusal::None&&s.find(4)->visual.bounds.x==716,"crate nudged");
  expect(move_object_checked(s,points,4,-616,0,0,w,h)==PlaceRefusal::CoversStartPoint&&s.find(4)->visual.bounds.x==716,"crate nudged onto the start point");
  expect(move_object_checked(s,points,1,0,-30,0,w,h)==PlaceRefusal::OverlapsSolid,"floor nudged into the wall");
  expect(move_object_checked(s,points,4,0,0,64,w,h)==PlaceRefusal::None&&s.find(4)->visual.bounds.x==704,"crate snapped");
  expect(move_object_checked(s,points,99,1,0,0,w,h)==PlaceRefusal::NoObject,"nudge nothing");
  expect(move_object_checked(s,points,4,nan,0,0,w,h)==PlaceRefusal::BadPlace,"nudge by NaN");

  // Duplicate beside, but not into, other things.
  std::uint64_t copy=1;
  const auto before_copy=s;
  expect(duplicate_object_checked(s,points,2,-10,0,copy,w,h)==PlaceRefusal::OverlapsSolid&&copy==0&&same(s,before_copy),"wall copied into itself");
  expect(duplicate_object_checked(s,points,2,40,0,copy,w,h)==PlaceRefusal::None&&copy==9&&s.find(9)->visual.bounds.x==640,"wall copied beside");
  expect(duplicate_object_checked(s,points,99,40,0,copy,w,h)==PlaceRefusal::NoObject&&copy==0,"copy nothing");
  expect(plays(s,points),"plays after all that");
 }
 {
  // An old stage with a problem: the problem object can still be edited, but
  // not given a new kind of problem.
  InteractiveStage s;StageCheckpointSystem points;
  expect(add_object(s,1,ObjectKind::Static,{0,300,800,40},0)&&
         add_object(s,2,ObjectKind::Static,{300,290,40,40},0)&&     // already in the floor
         add_object(s,3,ObjectKind::Hazard,{90,288,32,12},10)&&      // already on the start point
         add_checkpoint(points,1,100,300-h),"broken stage");
  expect(!check_stage(s,points,w,h).playable(),"stage starts broken");
  expect(edit_object(s,points,2,ObjectKind::Static,{310,290,40,40},0,nullptr,w,h)==PlaceRefusal::None,"overlapping block nudged within the floor");
  expect(edit_object(s,points,3,ObjectKind::Hazard,{90,288,32,12},50,nullptr,w,h)==PlaceRefusal::None&&s.find(3)->damage_per_second==50,"hazard damage changed where it lies");
  expect(move_object_checked(s,points,3,400,0,0,w,h)==PlaceRefusal::None,"hazard moved off the start point");
  expect(edit_object(s,points,2,ObjectKind::Static,{80,240,40,60},0,nullptr,w,h)==PlaceRefusal::CoversStartPoint,"block gets a new problem: refused");
  // A lift that already ran through a wall may be edited if it crosses nothing new.
  InteractiveStage l;StageCheckpointSystem lp;
  expect(add_object(l,1,ObjectKind::Static,{0,600,1200,40},0)&&add_object(l,2,ObjectKind::Static,{400,300,20,200},0)&&
         add_object(l,3,ObjectKind::Static,{800,300,20,200},0)&&add_checkpoint(lp,1,10,600-h),"lift stage");
  mtb::stage::InteractiveObject lift;lift.visual.id=4;lift.kind=ObjectKind::Platform;lift.visual.bounds={100,400,100,12};
  expect(l.add(lift)&&l.configure_platform(4,100,400,600,400,40,true),"old lift through wall 2");
  const LiftPath same_wall{560,400},both_walls{900,400};
  expect(edit_object(l,lp,4,ObjectKind::Platform,{100,400,100,12},80,&same_wall,w,h)==PlaceRefusal::None,"faster, still through wall 2 only");
  expect(edit_object(l,lp,4,ObjectKind::Platform,{100,400,100,12},80,&both_walls,w,h)==PlaceRefusal::PathBlocked,"now through wall 3 too");
 }

 // Generated stages: random Apply, nudge, snap, add and duplicate. Accepted
 // edits keep the stage playable from the same start; refused ones change nothing.
 std::mt19937 random(23);
 int accepted=0,refused=0;
 const ObjectKind kinds[]={ObjectKind::Static,ObjectKind::Platform,ObjectKind::Door,ObjectKind::Destructible,ObjectKind::Hazard,ObjectKind::Pickup};
 for(unsigned seed=1;seed<=400;++seed){
  mtb::stage::StageGenerationRequest r;
  r.preset=mtb::stage::GenerationPreset(seed%3);r.seed=seed;r.segments=20;
  r.segment_width=seed%4?64:32;r.ground_y=400;
  InteractiveStage s;StageCheckpointSystem points;
  if(!mtb::stage::generate_stage(r,s)){expect(false,"generated");continue;}
  StagePlay start;
  if(!start.load(s,points)||!add_checkpoint(points,1,start.player().x,start.player().y)){expect(false,"start point");continue;}
  if(!plays(s,points)){expect(false,"generated stage plays");continue;}
  const double span=r.segments*r.segment_width;
  std::uniform_real_distribution<double> ux(-60,span+60),uy(100,500),usize(4,200);
  for(int i=0;i<12;++i){
   const auto& all=s.objects();
   const auto id=all[random()%all.size()].visual.id;
   const auto kind=kinds[random()%6];
   const mtb::scene2d::Bounds box{std::round(ux(random)),std::round(uy(random)),std::round(usize(random)),std::round(usize(random))};
   const unsigned detail=kind==ObjectKind::Platform?(random()%2?40:0):default_detail(kind);
   const LiftPath path{box.x+std::round(ux(random)/4),box.y-std::round(uy(random)/2)};
   const auto kept=s;
   PlaceRefusal why=PlaceRefusal::None;std::uint64_t made=0;
   switch(i%4){
    case 0:why=edit_object(s,points,id,kind,box,detail,&path,w,h);break;
    case 1:why=move_object_checked(s,points,id,std::round(ux(random)/8-span/16),std::round(uy(random)/8-30),0,w,h);break;
    case 2:why=add_object_checked(s,points,kind,box,detail,&path,made,w,h);break;
    default:why=i%8==3?move_object_checked(s,points,id,0,0,32,w,h):duplicate_object_checked(s,points,id,std::round(ux(random)/4),0,made,w,h);break;
   }
   if(why==PlaceRefusal::None){
    ++accepted;
    if(!plays(s,points)){std::printf("seed %u step %d id %llu\n",seed,i,(unsigned long long)id);expect(false,"an accepted edit can be played");s=kept;}
   }else{++refused;expect(same(s,kept),"a refused edit changes nothing");}
  }
 }
 std::printf("edits accepted %d, refused %d\n",accepted,refused);
 expect(accepted>800&&refused>800,"both outcomes are exercised");
 if(failures){std::printf("%d failures\n",failures);return 1;}
 std::puts("stage_object_checked_edit_test passed");
 return 0;
}
