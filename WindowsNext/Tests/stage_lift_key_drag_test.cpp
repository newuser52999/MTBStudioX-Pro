// Dragging a lift's end point and a door's key in the Qt editor's Stage Studio:
// place_lift_end, set_door_key and pickup_at in AppShell/stage_object_editor.hpp.
// An accepted end gives a lift a path through no new ground, and the stage
// still plays; a refused one changes nothing.
#include "../Source/AppShell/stage_object_editor.hpp"
#include "../Source/Core/stage_generation.hpp"
#include "../Source/Core/stage_play.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>

using namespace mtb::app::stage_edit;
using mtb::scene2d::Bounds;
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
     x.start_x!=y.start_x||x.end_x!=y.end_x||x.start_y!=y.start_y||x.end_y!=y.end_y||x.speed!=y.speed||
     x.locked!=y.locked||x.required_key!=y.required_key||x.open!=y.open||x.door_progress!=y.door_progress)return false;
 }
 return true;
}
static bool plays(const InteractiveStage& s,const StageCheckpointSystem& points){
 if(!check_stage(s,points,w,h).playable())return false;
 StagePlay game;
 if(!game.load(s,points))return false;
 for(int i=0;i<120;++i)if(!game.update(1.0/60,{}))return false;
 return game.deaths()==0;
}
// Slides the box in many small steps: does it ever overlap `other`?
static bool sampled_hit(const Bounds& box,double dx,double dy,const Bounds& other,int steps){
 for(int i=0;i<=steps;++i){
  const double t=double(i)/steps;
  if(Bounds{box.x+dx*t,box.y+dy*t,box.width,box.height}.intersects(other))return true;
 }
 return false;
}
// Where a lift is after riding for `seconds`.
static Bounds after(InteractiveStage s,std::uint64_t id,double seconds){
 for(double t=0;t<seconds-1e-9;t+=1.0/60)s.advance_platforms(1.0/60);
 return s.find(id)->visual.bounds;
}

int main(){
 {
  // The sweep against fixed cases: edges that only touch do not count.
  using place_detail::sweep_hits;
  const Bounds wall{100,0,20,100};
  expect(sweep_hits({0,40,10,10},200,0,wall),"straight through a wall");
  expect(!sweep_hits({0,40,10,10},90,0,wall),"stops touching the wall");
  expect(sweep_hits({0,40,10,10},91,0,wall),"stops one unit inside");
  expect(!sweep_hits({0,100,10,10},300,0,wall),"slides along under it");
  expect(!sweep_hits({0,-30,10,10},300,0,wall),"passes over it");
  expect(sweep_hits({0,-30,10,10},300,60,wall),"diagonal clips its top");
  expect(!sweep_hits({0,-100,10,10},50,300,wall),"falls beside it");
  expect(sweep_hits({105,-50,10,10},0,0+60,wall),"drops onto it from above");
  expect(sweep_hits({105,40,10,10},0,0,wall),"already inside, not moving");
  expect(!sweep_hits({0,40,10,10},0,0,wall),"outside, not moving");
  // Against dense sampling: whatever sampling finds, the sweep finds; the
  // sweep finds little that sampling misses (only grazes thinner than a step).
  std::mt19937 random(5);
  std::uniform_int_distribution<int> c(-200,200),s(1,80);
  int missed=0,extra=0,hits=0;
  for(int i=0;i<20000;++i){
   const Bounds box{double(c(random)),double(c(random)),double(s(random)),double(s(random))};
   const Bounds other{double(c(random)),double(c(random)),double(s(random)),double(s(random))};
   const double dx=c(random),dy=c(random);
   const bool sweep=sweep_hits(box,dx,dy,other),sample=sampled_hit(box,dx,dy,other,2000);
   hits+=sweep;
   if(sample&&!sweep)++missed;
   if(sweep&&!sample)++extra;
  }
  std::printf("sweep: %d hits, %d missed, %d found that sampling missed\n",hits,missed,extra);
  expect(missed==0,"the sweep misses nothing that sampling finds");
  expect(hits>1000&&extra*200<hits,"the sweep agrees with sampling");
 }
 {
  // Floor 1, wall 2, ceiling 3, lift 4 rising 100, plain platform 5, door 6,
  // pickups 7 and 8, a second lift 9 far right; start at x 40.
  InteractiveStage s;StageCheckpointSystem points;
  const LiftPath up{200,200},side{1200,200};
  expect(add_object(s,1,ObjectKind::Static,{0,500,1400,40},0)&&
         add_object(s,2,ObjectKind::Static,{600,300,40,200},0)&&
         add_object(s,3,ObjectKind::Static,{150,80,200,20},0)&&
         add_object(s,4,ObjectKind::Platform,{200,300,100,12},60,&up)&&
         add_object(s,5,ObjectKind::Platform,{400,380,80,12},0)&&
         add_object(s,6,ObjectKind::Door,{900,428,24,72},0)&&
         add_object(s,7,ObjectKind::Pickup,{700,460,20,20},0)&&
         add_object(s,8,ObjectKind::Pickup,{705,465,20,20},0)&&
         add_object(s,9,ObjectKind::Platform,{1000,200,100,12},40,&side)&&
         add_checkpoint(points,1,40,500-h),"stage");
  expect(plays(s,points),"the stage plays");
  expect(lift_end_box(*s.find(4)).y==200&&is_lift(*s.find(4))&&!is_lift(*s.find(5))&&!is_lift(*s.find(1)),"lift helpers");

  // A new end: speed, place, list order and the way back are kept.
  expect(place_lift_end(s,4,200,150)==PlaceRefusal::None,"lift now rises 150");
  const auto* lift=s.find(4);
  expect(lift->end_x==200&&lift->end_y==150&&lift->start_x==200&&lift->start_y==300&&lift->speed==60&&lift->returning,"end set, the rest kept");
  expect(lift->visual.bounds.x==200&&lift->visual.bounds.y==300&&lift->progress==0,"starts its trip from where it is placed");
  expect(s.objects()[3].visual.id==4,"kept its place in the list");
  expect(std::abs(after(s,4,2.5).y-150)<1.5,"reaches the new end in 150 / 60 seconds");
  expect(std::abs(after(s,4,5).y-300)<1.5,"and comes back");
  expect(plays(s,points),"still plays");
  expect(place_lift_end(s,4,350,300)==PlaceRefusal::None&&s.find(4)->end_y==300,"sideways is fine");

  auto kept=s;
  const double nan=std::numeric_limits<double>::quiet_NaN(),inf=std::numeric_limits<double>::infinity();
  expect(place_lift_end(s,99,0,0)==PlaceRefusal::NoObject,"no such object");
  expect(place_lift_end(s,1,0,0)==PlaceRefusal::NotALift,"ground has no end point");
  expect(place_lift_end(s,5,400,200)==PlaceRefusal::NotALift,"a platform standing still has none");
  expect(place_lift_end(s,6,0,0)==PlaceRefusal::NotALift,"nor a door");
  expect(place_lift_end(s,4,200,300)==PlaceRefusal::NoTravel,"an end where it starts");
  expect(place_lift_end(s,4,nan,0)==PlaceRefusal::BadPlace&&place_lift_end(s,4,0,inf)==PlaceRefusal::BadPlace&&
         place_lift_end(s,4,200000,0)==PlaceRefusal::BadPlace,"bad numbers");
  expect(place_lift_end(s,4,200,40)==PlaceRefusal::PathBlocked,"up through the ceiling");
  expect(place_lift_end(s,4,200,494)==PlaceRefusal::PathBlocked,"down into the floor");
  expect(place_lift_end(s,4,200,488)==PlaceRefusal::None&&place_lift_end(s,4,350,300)==PlaceRefusal::None,"down to just touch the floor, and back");
  kept=s;
  expect(place_lift_end(s,4,700,300)==PlaceRefusal::PathBlocked,"sideways through the wall");
  expect(place_lift_end(s,4,700,330)==PlaceRefusal::PathBlocked,"diagonal down into the wall");
  expect(place_lift_end(s,4,350,400)==PlaceRefusal::PathBlocked,"down across the plain platform");
  expect(same(s,kept),"refusals changed nothing");
  expect(place_lift_end(s,4,700,180)==PlaceRefusal::None,"diagonal up clears the wall's top");
  // Another lift moves, so it does not block; and pickups, doors and hazards never do.
  expect(place_lift_end(s,4,1000,300)==PlaceRefusal::PathBlocked,"still the wall in the way");
  expect(place_lift_end(s,9,600,100)==PlaceRefusal::None,"lift 9 over the wall");
  expect(place_lift_end(s,9,850,380)==PlaceRefusal::None,"lift 9 down past the door and the other lift's path");

  // An old stage whose lift already runs through ground: it may still be
  // edited along that ground, but not into anything new.
  InteractiveStage old;StageCheckpointSystem op;
  const LiftPath through{100,0};
  expect(add_object(old,1,ObjectKind::Static,{-100,500,800,40},0)&&add_object(old,2,ObjectKind::Static,{50,100,200,20},0)&&
         add_object(old,3,ObjectKind::Static,{400,100,20,200},0)&&
         add_object(old,4,ObjectKind::Platform,{100,300,100,12},50,&through)&&add_checkpoint(op,1,0,500-h),"old stage");
  expect(place_lift_end(old,4,100,-20)==PlaceRefusal::None,"same ceiling, longer trip");
  expect(place_lift_end(old,4,450,0)==PlaceRefusal::PathBlocked,"a new wall is refused");
 }
 {
  // Keys.
  InteractiveStage s;StageCheckpointSystem points;
  expect(add_object(s,1,ObjectKind::Static,{0,500,1000,40},0)&&add_object(s,2,ObjectKind::Door,{600,428,24,72},0)&&
         add_object(s,3,ObjectKind::Pickup,{300,460,20,20},0)&&add_object(s,4,ObjectKind::Pickup,{305,465,20,20},0)&&
         add_object(s,5,ObjectKind::Hazard,{700,488,32,12},25)&&add_checkpoint(points,1,40,500-h),"stage");
  expect(pickup_at(s,302,462)==3&&pickup_at(s,310,470)==4&&pickup_at(s,324,484)==4&&pickup_at(s,610,450)==0&&pickup_at(s,0,0)==0,
         "the pickup under the mouse, the one on top first");
  s.find(2);  // door 2 starts unlocked
  const double speed=s.find(2)->door_speed;
  expect(set_door_key(s,points,2,4)==PlaceRefusal::None,"key 4 locks door 2");
  expect(s.find(2)->locked&&s.find(2)->required_key==4&&s.find(2)->door_speed==speed,"locked to it, speed kept");
  expect(check_stage(s,points,w,h).playable()&&plays(s,points),"a keyed door plays");
  auto kept=s;
  expect(set_door_key(s,points,9,3)==PlaceRefusal::NoObject,"no such door");
  expect(set_door_key(s,points,3,4)==PlaceRefusal::NotADoor,"a pickup takes no key");
  expect(set_door_key(s,points,2,1)==PlaceRefusal::NotAPickup,"ground is not a key");
  expect(set_door_key(s,points,2,5)==PlaceRefusal::NotAPickup,"nor a hazard");
  expect(set_door_key(s,points,2,2)==PlaceRefusal::NotAPickup,"nor the door itself");
  expect(set_door_key(s,points,2,77)==PlaceRefusal::NotAPickup,"nor a missing id");
  expect(same(s,kept),"refusals changed nothing");
  expect(set_door_key(s,points,2,3)==PlaceRefusal::None&&s.find(2)->required_key==3,"another key");
  expect(set_door_key(s,points,2,0)==PlaceRefusal::None&&!s.find(2)->locked&&!s.find(2)->required_key,"key 0 unlocks");
  expect(plays(s,points),"plays unlocked");
  // The key's pickup removed: check_stage says so, and dragging it on again mends it.
  expect(set_door_key(s,points,2,4)==PlaceRefusal::None&&s.remove(4),"key removed");
  expect(check_stage(s,points,w,h).problem==StageProblem::DoorKeyMissing,"door's key missing");
  expect(set_door_key(s,points,2,3)==PlaceRefusal::None&&check_stage(s,points,w,h).playable(),"mended with another key");

  // A door saved open over a start point would close on it: refused.
  InteractiveStage open;StageCheckpointSystem op;
  expect(add_object(open,1,ObjectKind::Static,{0,500,600,40},0)&&add_object(open,2,ObjectKind::Door,{100,428,24,72},0)&&
         add_object(open,3,ObjectKind::Pickup,{300,460,20,20},0),"open door stage");
  auto objects=open.objects();
  objects[1].open=true;objects[1].door_progress=1;
  InteractiveStage restored;
  expect(restored.replace_all(objects)&&restored.door_passable(2),"the door is open");
  expect(add_checkpoint(op,1,100,500-h)&&check_stage(restored,op,w,h).playable(),"start point in the open doorway");
  const auto before=restored;
  expect(set_door_key(restored,op,2,3)==PlaceRefusal::CoversStartPoint&&same(restored,before),"closing it on the start point is refused");
 }

 // Generated stages with a lift added: random ends. Accepted ends run
 // through no new fixed ground and the stage still plays; refused ends change
 // nothing. Keys go to random objects; only pickups are taken.
 std::mt19937 random(23);
 int accepted=0,refused=0,keyed=0,unkeyed=0;
 for(unsigned seed=1;seed<=300;++seed){
  mtb::stage::StageGenerationRequest r;
  r.preset=mtb::stage::GenerationPreset(seed%3);r.seed=seed;r.segments=24;
  r.segment_width=seed%4?64:32;r.ground_y=400;
  InteractiveStage s;StageCheckpointSystem points;
  if(!mtb::stage::generate_stage(r,s)){expect(false,"generated");continue;}
  StagePlay start;
  if(!start.load(s,points)||!add_checkpoint(points,1,start.player().x,start.player().y)){expect(false,"start point");continue;}
  const double span=r.segments*r.segment_width;
  std::uniform_real_distribution<double> ux(-60,span+60),uy(0,500);
  Bounds b;
  const auto lift=next_object_id(s);
  if(!free_place(s,points,ObjectKind::Platform,ux(random),b,w,h)){expect(false,"room for a lift");continue;}
  const LiftPath path{b.x,b.y-60};
  if(!add_object(s,lift,ObjectKind::Platform,b,40,&path)){expect(false,"lift added");continue;}
  // The ground the lift passed through before any edit.
  const auto* l=s.find(lift);
  const auto allowed=place_detail::path_blockers(s,*l,l->end_x,l->end_y);
  if(!plays(s,points))continue;  // a lift over the start point's head, say: not this test's business
  for(int i=0;i<20;++i){
   const double x=std::round(i%2?ux(random):b.x+std::round((ux(random)-span/2)/8)),y=std::round(uy(random));
   const auto kept=s;
   if(place_lift_end(s,lift,x,y)==PlaceRefusal::None){
    ++accepted;
    const auto* moved=s.find(lift);
    for(const auto id:place_detail::path_blockers(s,*moved,moved->end_x,moved->end_y))
     expect(std::find(allowed.begin(),allowed.end(),id)!=allowed.end(),"an accepted path crosses no new ground");
    // Sampled too, so the sweep is not judging itself.
    for(const auto& o:s.objects())
     if(o.visual.id!=lift&&place_detail::fixed_solid(o)&&
        std::find(allowed.begin(),allowed.end(),o.visual.id)==allowed.end()&&
        sampled_hit({moved->start_x,moved->start_y,moved->visual.bounds.width,moved->visual.bounds.height},
                    moved->end_x-moved->start_x,moved->end_y-moved->start_y,o.visual.bounds,400))
      expect(false,"sampling finds no new ground on an accepted path");
    if(!plays(s,points)){std::printf("seed %u end %g,%g\n",seed,x,y);expect(false,"an accepted end can be played");s=kept;}
   }else{++refused;expect(same(s,kept),"a refused end changes nothing");}
  }
  // Keys: a door, then random targets.
  if(!free_place(s,points,ObjectKind::Door,ux(random),b,w,h))continue;
  const auto door=next_object_id(s);
  if(!add_object(s,door,ObjectKind::Door,b,0))continue;
  if(free_place(s,points,ObjectKind::Pickup,ux(random),b,w,h))add_object(s,next_object_id(s),ObjectKind::Pickup,b,0);
  for(int i=0;i<6;++i){
   const auto& all=s.objects();
   const auto target=i==5?0:all[random()%all.size()].visual.id;
   const auto* t=s.find(target);
   const bool is_pickup=t&&t->kind==ObjectKind::Pickup;  // s is replaced below
   const auto kept=s;
   const auto why=set_door_key(s,points,door,target);
   if(target==0||is_pickup){
    expect(why==PlaceRefusal::None,"a pickup is always a key");
    ++keyed;
    expect(s.find(door)->required_key==target&&check_stage(s,points,w,h).problem!=StageProblem::DoorKeyMissing,"door keyed");
   }else{++unkeyed;expect(why==PlaceRefusal::NotAPickup&&same(s,kept),"anything else is refused");}
  }
 }
 std::printf("lift ends accepted %d, refused %d; keys set %d, refused %d\n",accepted,refused,keyed,unkeyed);
 expect(accepted>1000&&refused>1000,"both outcomes are exercised");
 expect(keyed>200&&unkeyed>200,"keys both ways");
 if(failures){std::printf("%d failures\n",failures);return 1;}
 std::puts("stage_lift_key_drag_test passed");
 return 0;
}
