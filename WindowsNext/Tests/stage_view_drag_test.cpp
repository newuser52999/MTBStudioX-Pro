// Dragging in the native stage view (AppShell/stage_view_drag.hpp): the view
// fits the stage, a press picks up what the Qt view would, and every drop goes
// through the checked rules: accepted drops still play from a start point,
// refused ones change nothing, and a press without a drag changes nothing.
#include "../Source/AppShell/stage_view_drag.hpp"
#include "../Source/Core/stage_generation.hpp"
#include "../Source/Core/stage_play.hpp"
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>

using namespace mtb::app;
using namespace mtb::app::stage_view;
using mtb::scene2d::Bounds;
using mtb::stage::InteractiveStage;
using mtb::stage::ObjectKind;
using mtb::stage::StageCheckpointSystem;
using mtb::stage::StagePlay;

static constexpr double pw=StagePlay::player_width,ph=StagePlay::player_height;
static int failures=0;
static void expect(bool ok,const char* what){if(!ok){std::printf("FAILED: %s\n",what);++failures;}}
static bool same(const InteractiveStage& a,const InteractiveStage& b){
 if(a.objects().size()!=b.objects().size())return false;
 for(std::size_t i=0;i<a.objects().size();++i){
  const auto& x=a.objects()[i];const auto& y=b.objects()[i];
  if(x.visual.id!=y.visual.id||x.kind!=y.kind||x.visual.bounds.x!=y.visual.bounds.x||x.visual.bounds.y!=y.visual.bounds.y||
     x.visual.bounds.width!=y.visual.bounds.width||x.visual.bounds.height!=y.visual.bounds.height||
     x.end_x!=y.end_x||x.end_y!=y.end_y||x.locked!=y.locked||x.required_key!=y.required_key)return false;
 }
 return true;
}
static bool same_points(const StageCheckpointSystem& a,const StageCheckpointSystem& b){
 const auto x=a.snapshot(),y=b.snapshot();
 if(x.size()!=y.size())return false;
 for(std::size_t i=0;i<x.size();++i)if(x[i].id!=y[i].id||x[i].x!=y[i].x||x[i].y!=y[i].y)return false;
 return true;
}
static bool plays(const InteractiveStage& s,const StageCheckpointSystem& points){
 if(!stage_edit::check_stage(s,points,pw,ph).playable())return false;
 StagePlay game;
 if(!game.load(s,points))return false;
 for(int i=0;i<90;++i)if(!game.update(1.0/60,{}))return false;
 return game.deaths()==0;
}
// Middle of a world box on screen.
static void centre(const View& v,const Bounds& b,double& sx,double& sy){sx=v.screen_x(b.x+b.width/2);sy=v.screen_y(b.y+b.height/2);}

int main(){
 // A small stage: ground, a wall to its right, a lift, a door and a pickup.
 InteractiveStage s;StageCheckpointSystem points;
 expect(stage_edit::add_object(s,1,ObjectKind::Static,{0,400,800,40},0),"ground");
 expect(stage_edit::add_object(s,2,ObjectKind::Static,{600,300,40,100},0),"wall");
 const stage_edit::LiftPath path{300,200};
 expect(stage_edit::add_object(s,3,ObjectKind::Platform,{300,330,96,16},40,&path),"lift");
 expect(stage_edit::add_object(s,4,ObjectKind::Door,{480,336,24,64},0),"door");
 expect(stage_edit::add_object(s,5,ObjectKind::Pickup,{150,370,16,16},0),"pickup");
 expect(stage_edit::add_checkpoint(points,1,40,400-ph),"start point");
 expect(plays(s,points),"the small stage plays");

 // Fitting: the whole world is on screen, centred, and maps back exactly.
 const auto world=world_bounds(s,points.snapshot(),pw,ph);
 const View v=fit(world,640,360);
 {
  const auto r=v.to_screen(world);
  expect(r.x>=9.999&&r.y>=9.999&&r.right()<=630.001&&r.bottom()<=350.001,"world fits inside the margin");
  expect(std::abs((r.x-10)-(630-r.right()))<1e-6||std::abs((r.y-10)-(350-r.bottom()))<1e-6,"centred");
  expect(std::abs(v.world_x(v.screen_x(123.5))-123.5)<1e-9&&std::abs(v.world_y(v.screen_y(-7))+7)<1e-9,"round trip");
  const auto empty=world_bounds(InteractiveStage{},{},pw,ph);
  expect(empty.width==1024&&empty.height==512,"empty stage default area");
  const View tiny=fit(world,0,0);
  expect(tiny.scale>0&&std::isfinite(tiny.scale),"a zero-sized window gives a usable view");
 }

 // Hit testing order.
 {
  double sx,sy;
  centre(v,{40,400-ph,pw,ph},sx,sy);
  auto hit=hit_test(s,points.snapshot(),0,v,sx,sy,pw,ph);
  expect(hit.part==Part::StartPoint&&hit.id==1,"a start point is picked over the ground");
  centre(v,{100,400,10,40},sx,sy);
  hit=hit_test(s,points.snapshot(),0,v,sx,sy,pw,ph);
  expect(hit.part==Part::Body&&hit.id==1,"ground body");
  // Grips only for the selected object.
  const auto eg=end_grip(*s.find(3),v);
  hit=hit_test(s,points.snapshot(),0,v,eg.x+6,eg.y+6,pw,ph);
  expect(hit.part!=Part::LiftEnd,"no lift end grip unless selected");
  hit=hit_test(s,points.snapshot(),3,v,eg.x+6,eg.y+6,pw,ph);
  expect(hit.part==Part::LiftEnd&&hit.id==3,"selected lift end grip");
  const auto kg=key_grip(*s.find(4),v);
  hit=hit_test(s,points.snapshot(),4,v,kg.x+6,kg.y+6,pw,ph);
  expect(hit.part==Part::DoorKey&&hit.id==4,"selected door key grip");
  const auto corner=corner_handle(v.to_screen(s.find(2)->visual.bounds));
  hit=hit_test(s,points.snapshot(),2,v,corner.x+5,corner.y+5,pw,ph);
  expect(hit.part==Part::Corner&&hit.id==2,"selected corner handle");
  hit=hit_test(s,points.snapshot(),0,v,2,2,pw,ph);
  expect(hit.part==Part::None,"empty sky");
 }

 // Press without a drag: selection only, nothing changes, no undo step.
 {
  Drag d;const auto kept=s;const auto kept_points=points;
  double sx,sy;centre(v,s.find(2)->visual.bounds,sx,sy);
  const auto hit=d.press(s,points,v,sx,sy,pw,ph);
  expect(hit.part==Part::Body&&d.selected_object==2&&d.selected_point==0,"press selects the wall");
  expect(!d.move(v,sx+1,sy+1),"a tiny wobble is not a drag");
  const auto drop=d.release(s,points);
  expect(drop.outcome==Outcome::Nothing&&same(s,kept)&&same_points(points,kept_points),"click changes nothing");
  d.press(s,points,v,1,1,pw,ph);
  expect(d.selected_object==0&&d.selected_point==0&&!d.active(),"pressing sky clears the selection");
 }

 // Moving the wall onto the start point is refused and changes nothing.
 {
  Drag d;const auto kept=s;
  double sx,sy;centre(v,s.find(2)->visual.bounds,sx,sy);
  d.press(s,points,v,sx,sy,pw,ph);
  // Start point middle at x 52; wall middle at x 620: 568 world units left.
  d.move(v,sx-568*v.scale,sy);
  expect(!d.fits(s,points),"shown red over the start point");
  const auto drop=d.release(s,points);
  expect(drop.outcome==Outcome::Refused&&drop.why==stage_edit::PlaceRefusal::CoversStartPoint&&same(s,kept),"refused, unchanged");
  expect(*drop_text(drop)!=0,"a refusal has words");
 }
 // Moving it a little to the left is accepted, in whole units.
 {
  Drag d;
  double sx,sy;centre(v,s.find(2)->visual.bounds,sx,sy);
  d.press(s,points,v,sx,sy,pw,ph);
  d.move(v,sx-40.3*v.scale,sy);
  expect(d.fits(s,points),"shown green");
  const auto drop=d.release(s,points);
  const auto& b=s.find(2)->visual.bounds;
  expect(drop.outcome==Outcome::Changed&&b.x==560&&b.y==300&&b.width==40&&b.height==100,"wall moved 40 left");
  expect(plays(s,points),"still plays");
 }
 // Resizing by the corner; never under the minimum size.
 {
  Drag d;d.selected_object=2;
  const auto c=corner_handle(v.to_screen(s.find(2)->visual.bounds));
  d.press(s,points,v,c.x+5,c.y+5,pw,ph);
  expect(d.held().part==Part::Corner,"corner held");
  d.move(v,c.x+5-1000*v.scale,c.y+5-1000*v.scale);
  expect(d.target().width==stage_edit::min_object_size&&d.target().height==stage_edit::min_object_size,"clamped to the minimum");
  d.move(v,c.x+5+20*v.scale,c.y+5-10*v.scale);
  const auto drop=d.release(s,points);
  const auto& b=s.find(2)->visual.bounds;
  expect(drop.outcome==Outcome::Changed&&b.width==60&&b.height==90&&b.x==560&&b.y==300,"resized from the corner");
 }
 // Lift end: into the ground is refused, into open sky taken.
 {
  Drag d;d.selected_object=3;const auto kept=s;
  const auto g=end_grip(*s.find(3),v);
  d.press(s,points,v,g.x+6,g.y+6,pw,ph);
  d.move(v,g.x+6,g.y+6+250*v.scale);   // down through the ground
  expect(!d.fits(s,points),"lift end in the ground shown red");
  auto drop=d.release(s,points);
  expect(drop.outcome==Outcome::Refused&&drop.why==stage_edit::PlaceRefusal::PathBlocked&&same(s,kept),"lift end through ground refused");
  d.press(s,points,v,g.x+6,g.y+6,pw,ph);
  d.move(v,g.x+6-100*v.scale,g.y+6);
  drop=d.release(s,points);
  expect(drop.outcome==Outcome::Changed&&s.find(3)->end_x==200&&s.find(3)->end_y==200,"lift end moved");
  expect(plays(s,points),"still plays with the new lift end");
 }
 // Door key: over sky keeps the key; over the pickup locks the door to it.
 {
  Drag d;d.selected_object=4;const auto kept=s;
  const auto g=key_grip(*s.find(4),v);
  d.press(s,points,v,g.x+6,g.y+6,pw,ph);
  d.move(v,5,5);
  expect(!d.fits(s,points),"no pickup under the key: red");
  auto drop=d.release(s,points);
  expect(drop.outcome==Outcome::Nothing&&same(s,kept),"let go over sky: kept");
  d.press(s,points,v,g.x+6,g.y+6,pw,ph);
  double sx,sy;centre(v,s.find(5)->visual.bounds,sx,sy);
  d.move(v,sx,sy);
  expect(d.fits(s,points),"over the pickup: green");
  drop=d.release(s,points);
  expect(drop.outcome==Outcome::Changed&&s.find(4)->locked&&s.find(4)->required_key==5,"door locked to the pickup");
  const auto again=s;
  d.press(s,points,v,g.x+6,g.y+6,pw,ph);d.move(v,sx,sy);
  drop=d.release(s,points);
  expect(drop.outcome==Outcome::Nothing&&same(s,again),"same key again: no undo step");
 }
 // Start point: onto ground stands; into empty sky with nothing below refused.
 {
  Drag d;const auto kept_points=points;
  double sx,sy;centre(v,{40,400-ph,pw,ph},sx,sy);
  d.press(s,points,v,sx,sy,pw,ph);
  expect(d.selected_point==1&&d.selected_object==0,"start point selected");
  d.move(v,sx+(-300)*v.scale,sy);   // left of the ground, nothing below
  expect(!d.fits(s,points),"nothing to stand on: red");
  auto drop=d.release(s,points);
  expect(drop.outcome==Outcome::Refused&&drop.no_ground&&same_points(points,kept_points),"refused, start point kept");
  d.press(s,points,v,sx,sy,pw,ph);
  d.move(v,sx+60*v.scale,sy-100*v.scale);   // above the ground: falls onto it
  drop=d.release(s,points);
  const auto p=points.snapshot().front();
  expect(drop.outcome==Outcome::Changed&&std::abs(p.x-100)<1e-9&&p.y==400-ph,"start point stands on the ground below");
  expect(plays(s,points),"still plays from the moved start point");
 }
 // Bad numbers never reach the stage.
 {
  Drag d;const auto kept=s;
  double sx,sy;centre(v,s.find(1)->visual.bounds,sx,sy);
  d.press(s,points,v,sx,sy,pw,ph);
  expect(!d.move(v,std::numeric_limits<double>::quiet_NaN(),sy),"NaN mouse ignored");
  d.move(v,sx+1e12,sy);
  const auto drop=d.release(s,points);
  expect(drop.outcome==Outcome::Refused&&same(s,kept),"a drop far beyond the stage is refused");
 }

 // Random drags on generated stages, through the screen like the window.
 std::mt19937 random(31);
 int changed=0,refused=0,nothing=0;
 for(unsigned seed=1;seed<=250;++seed){
  mtb::stage::StageGenerationRequest r;
  r.preset=mtb::stage::GenerationPreset(seed%3);r.seed=seed;r.segments=20;
  r.segment_width=seed%4?64:32;r.ground_y=400;
  InteractiveStage g;StageCheckpointSystem gp;
  if(!mtb::stage::generate_stage(r,g)){expect(false,"generated");continue;}
  StagePlay start;
  if(!start.load(g,gp)||!stage_edit::add_checkpoint(gp,1,start.player().x,start.player().y)){expect(false,"start");continue;}
  Bounds b;
  if(stage_edit::free_place(g,gp,ObjectKind::Platform,r.segments*r.segment_width/2,b,pw,ph)){
   const stage_edit::LiftPath lp{b.x,b.y-60};
   stage_edit::add_object(g,stage_edit::next_object_id(g),ObjectKind::Platform,b,40,&lp);
  }
  if(stage_edit::free_place(g,gp,ObjectKind::Door,r.segments*r.segment_width/3,b,pw,ph))
   stage_edit::add_object(g,stage_edit::next_object_id(g),ObjectKind::Door,b,0);
  if(stage_edit::free_place(g,gp,ObjectKind::Pickup,r.segments*r.segment_width/4,b,pw,ph))
   stage_edit::add_object(g,stage_edit::next_object_id(g),ObjectKind::Pickup,b,0);
  if(!plays(g,gp))continue;
  const double width=seed%2?800:1280,height=seed%2?400:600;
  std::uniform_real_distribution<double> ux(0,width),uy(0,height),step(-200,200);
  Drag d;
  for(int i=0;i<24;++i){
   const View gv=fit(world_bounds(g,gp.snapshot(),pw,ph),width,height);
   // Half the presses aim at the selected object's grips.
   double sx=ux(random),sy=uy(random);
   if(const auto* o=g.find(d.selected_object);o&&i%2){
    Rect grip=corner_handle(gv.to_screen(o->visual.bounds));
    if(stage_edit::is_lift(*o)&&random()%2)grip=end_grip(*o,gv);
    else if(o->kind==ObjectKind::Door&&random()%2)grip=key_grip(*o,gv);
    sx=grip.x+grip.width/2;sy=grip.y+grip.height/2;
   }
   const auto kept=g;const auto kept_points=gp;
   d.press(g,gp,gv,sx,sy,pw,ph);
   if(!d.active()){
    // Press something next time.
    if(!g.objects().empty())d.selected_object=g.objects()[random()%g.objects().size()].visual.id;
    continue;
   }
   const double tx=sx+step(random),ty=sy+step(random);
   d.move(gv,(sx+tx)/2,(sy+ty)/2);d.move(gv,tx,ty);
   const bool shown=d.fits(g,gp);
   const auto drop=d.release(g,gp);
   if(drop.outcome==Outcome::Changed){
    ++changed;
    expect(shown,"a taken drop was shown green");
    if(!plays(g,gp)){std::printf("seed %u drop %d part %d\n",seed,i,int(drop.part));expect(false,"an accepted drop still plays");g=kept;gp=kept_points;}
   }else{
    drop.outcome==Outcome::Refused?++refused:++nothing;
    expect(same(g,kept)&&same_points(gp,kept_points),"a refused or empty drop changes nothing");
    if(drop.outcome==Outcome::Refused)expect(!shown,"a refused drop was shown red");
   }
  }
 }
 std::printf("drops changed %d, refused %d, nothing %d\n",changed,refused,nothing);
 expect(changed>300&&refused>100,"both outcomes exercised");
 if(failures){std::printf("%d failures\n",failures);return 1;}
 std::puts("stage_view_drag_test passed");
 return 0;
}
