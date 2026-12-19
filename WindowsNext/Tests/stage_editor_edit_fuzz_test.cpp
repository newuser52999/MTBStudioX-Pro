// The stage editor's promise, fuzzed: "either editor leaves a playable stage
// playable". Random stages that pass check_stage (the Play button's own
// check) get long runs of random editor actions: drag and resize
// (place_object), drag a lift's end (place_lift_end), drop a door's key
// (set_door_key), Apply from the fields (edit_object), Add, nudge and snap,
// duplicate, a free place for a new object (free_place), dropping a start
// point (stand_start_point) and adding one beside the last (next_start_place),
// with undo and redo through EditHistory in between.
// After every accepted action the stage must still pass check_stage; a
// refused action must leave the stage exactly as it was; ids stay unique and
// every number finite; undo and redo give back exactly the states recorded.
#include "../Source/AppShell/stage_object_editor.hpp"
#include "../Source/Core/stage_play.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <set>
#include <vector>

using namespace mtb::app::stage_edit;
using mtb::stage::CheckpointState;
using mtb::stage::InteractiveObject;
using mtb::stage::InteractiveStage;
using mtb::stage::ObjectKind;
using mtb::stage::StageCheckpointSystem;
using mtb::stage::StagePlay;

static constexpr double pw=StagePlay::player_width, ph=StagePlay::player_height;

static int fail(int code,const char* what,unsigned seed=0,int step=-1){
 std::printf("check %d failed: %s (seed %u, step %d)\n",code,what,seed,step);return code;
}

static InteractiveObject make(std::uint64_t id,ObjectKind kind,double x,double y,double w,double h){
 InteractiveObject o;o.visual.id=id;o.visual.bounds={x,y,w,h};o.kind=kind;
 if(kind==ObjectKind::Destructible)o.health=50;
 return o;
}

static bool same(const InteractiveObject& a,const InteractiveObject& b){
 const auto& p=a.visual;const auto& q=b.visual;
 return p.id==q.id&&p.bounds.x==q.bounds.x&&p.bounds.y==q.bounds.y&&p.bounds.width==q.bounds.width&&
  p.bounds.height==q.bounds.height&&p.layer==q.layer&&p.visible==q.visible&&p.collidable==q.collidable&&
  a.kind==b.kind&&a.health==b.health&&a.enabled==b.enabled&&a.carrier==b.carrier&&a.vx==b.vx&&a.vy==b.vy&&
  a.previous_x==b.previous_x&&a.previous_y==b.previous_y&&a.impact_damage==b.impact_damage&&
  a.start_x==b.start_x&&a.start_y==b.start_y&&a.end_x==b.end_x&&a.end_y==b.end_y&&a.speed==b.speed&&
  a.progress==b.progress&&a.returning==b.returning&&a.locked==b.locked&&a.open==b.open&&
  a.required_key==b.required_key&&a.door_progress==b.door_progress&&a.door_speed==b.door_speed&&
  a.damage_per_second==b.damage_per_second&&a.active_period==b.active_period&&
  a.inactive_period==b.inactive_period&&a.phase==b.phase&&a.hazard_enabled==b.hazard_enabled;
}
static bool same(const InteractiveStage& a,const InteractiveStage& b){
 if(a.objects().size()!=b.objects().size())return false;
 for(std::size_t i=0;i<a.objects().size();++i)if(!same(a.objects()[i],b.objects()[i]))return false;
 return true;
}
static bool same(const StageCheckpointSystem& a,const StageCheckpointSystem& b){
 const auto p=a.snapshot(),q=b.snapshot();
 if(p.size()!=q.size()||a.active_id()!=b.active_id())return false;
 for(std::size_t i=0;i<p.size();++i)
  if(p[i].id!=q[i].id||p[i].x!=q[i].x||p[i].y!=q[i].y||p[i].active!=q[i].active)return false;
 return true;
}
static bool same(const StageSnapshot& a,const StageSnapshot& b){return same(a.objects,b.objects)&&same(a.points,b.points);}

static bool sound(const InteractiveStage& stage,const StageCheckpointSystem& points){
 std::set<std::uint64_t> ids;
 for(const auto& o:stage.objects()){
  if(!o.visual.id||!ids.insert(o.visual.id).second)return false;
  const auto& b=o.visual.bounds;
  for(const double v:{b.x,b.y,b.width,b.height,o.start_x,o.start_y,o.end_x,o.end_y,o.speed,o.previous_x,o.previous_y})
   if(!std::isfinite(v))return false;
  if(b.width<=0||b.height<=0)return false;
 }
 for(const auto& p:points.snapshot())if(!std::isfinite(p.x)||!std::isfinite(p.y))return false;
 return true;
}

// A random stage built as the editor builds one, kept only when check_stage
// would let it play (the same generator as stage_play_editor_soak_test).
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
  if(kind==ObjectKind::Hazard)stage.configure_hazard(id,U(1,300),0,0);
  if(kind==ObjectKind::Door)doors.push_back(id);
  if(kind==ObjectKind::Pickup)pickups.push_back(id);
  ++id;
 }
 for(auto door:doors)
  if(!pickups.empty()&&rng()%2)stage.configure_door(door,true,pickups[rng()%pickups.size()]);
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

enum Action { Place,LiftEnd,DoorKey,Edit,Add,Nudge,Snap,Duplicate,FreePlace,StandStart,NextStart,Undo,Redo,ActionCount };
static const char* action_name(int a){
 static const char* names[]={"place_object","place_lift_end","set_door_key","edit_object","add_object_checked",
  "move_object_checked (nudge)","move_object_checked (snap)","duplicate_object_checked","free_place + add",
  "stand_start_point","next_start_place","undo","redo"};
 return a>=0&&a<ActionCount?names[a]:"?";
}

int main(){
 unsigned stages=0,steps=0;
 unsigned accepted[ActionCount]={},refused[ActionCount]={};
 for(unsigned seed=1;stages<300&&seed<5000;++seed){
  std::mt19937 rng(seed);
  StageSnapshot now;
  if(!random_stage(rng,now.objects,now.points))continue;
  ++stages;
  auto U=[&](double a,double b){return std::uniform_real_distribution<double>(a,b)(rng);};
  auto pick=[&]()->std::uint64_t{
   const auto& all=now.objects.objects();
   if(all.empty()||rng()%16==0)return 1+rng()%64;           // sometimes an id that is not there
   return all[rng()%all.size()].visual.id;
  };
  auto pick_kind=[&]{return static_cast<ObjectKind>(rng()%6);};
  auto pick_detail=[&](ObjectKind kind)->unsigned{
   switch(rng()%4){
    case 0:return 0;
    case 1:return default_detail(kind);
    case 2:return static_cast<unsigned>(pick());         // a door keyed to some object
    default:return 1+rng()%300;
   }
  };
  EditHistory history(16);
  std::vector<StageSnapshot> undo_model,redo_model;  // what undo and redo must give back
  for(int step=0;step<250;++step,++steps){
   const int action=static_cast<int>(rng()%ActionCount);
   const StageSnapshot before=now;
   bool ok=false;
   switch(action){
    case Place:{
     const auto id=pick();const auto* o=now.objects.find(id);
     const double x=o?o->visual.bounds.x+U(-120,120):U(-50,1400),y=o?o->visual.bounds.y+U(-80,80):U(0,400);
     const double w=rng()%3?(o?o->visual.bounds.width:32):U(1,300),h=rng()%3?(o?o->visual.bounds.height:32):U(1,120);
     ok=place_object(now.objects,now.points,id,x,y,w,h,pw,ph)==PlaceRefusal::None;
     break;
    }
    case LiftEnd:{
     const auto id=pick();const auto* o=now.objects.find(id);
     const double x=o?o->visual.bounds.x+U(-300,300):0,y=o?o->visual.bounds.y+U(-200,200):0;
     ok=place_lift_end(now.objects,id,x,y)==PlaceRefusal::None;
     break;
    }
    case DoorKey:{
     std::uint64_t door=pick(),key=rng()%3?pick():0;
     ok=set_door_key(now.objects,now.points,door,key,pw,ph)==PlaceRefusal::None;
     break;
    }
    case Edit:{
     const auto id=pick();const auto* o=now.objects.find(id);
     const auto kind=rng()%2&&o?o->kind:pick_kind();
     mtb::scene2d::Bounds b=o?o->visual.bounds:mtb::scene2d::Bounds{U(0,1300),U(0,320),U(4,200),U(4,90)};
     if(rng()%2){b.x+=U(-60,60);b.y+=U(-60,60);}
     if(rng()%3==0){b.width=U(2,250);b.height=U(2,100);}
     LiftPath path{b.x+U(-200,200),b.y+U(-150,150)};
     ok=edit_object(now.objects,now.points,id,kind,b,pick_detail(kind),rng()%2?&path:nullptr,pw,ph)==PlaceRefusal::None;
     break;
    }
    case Add:{
     const auto kind=pick_kind();
     const mtb::scene2d::Bounds b{U(-100,1500),U(0,360),U(2,200),U(2,90)};
     LiftPath path{b.x+U(-200,200),b.y+U(-150,150)};
     std::uint64_t id=0;
     ok=add_object_checked(now.objects,now.points,kind,b,pick_detail(kind),rng()%2?&path:nullptr,id,pw,ph)==PlaceRefusal::None;
     if(ok&&!now.objects.find(id))return fail(1,"an accepted Add gives back the new object's id",seed,step);
     break;
    }
    case Nudge:
     ok=move_object_checked(now.objects,now.points,pick(),U(-40,40),U(-40,40),0,pw,ph)==PlaceRefusal::None;
     break;
    case Snap:
     ok=move_object_checked(now.objects,now.points,pick(),0,0,1u<<(rng()%6),pw,ph)==PlaceRefusal::None;
     break;
    case Duplicate:{
     std::uint64_t copy=0;
     ok=duplicate_object_checked(now.objects,now.points,pick(),U(-200,200),U(-100,100),copy,pw,ph)==PlaceRefusal::None;
     if(ok&&!now.objects.find(copy))return fail(2,"an accepted duplicate gives back the copy's id",seed,step);
     break;
    }
    case FreePlace:{
     const auto kind=pick_kind();
     mtb::scene2d::Bounds b;
     if(free_place(now.objects,now.points,kind,U(0,1400),b,pw,ph)){
      std::uint64_t id=0;
      // A free place is one the editor accepts for that kind with its default setting.
      const auto why=add_object_checked(now.objects,now.points,kind,b,default_detail(kind),nullptr,id,pw,ph);
      if(why!=PlaceRefusal::None){
       std::printf("  kind %d at %.1f,%.1f %.1fx%.1f: %ls\n",static_cast<int>(kind),b.x,b.y,b.width,b.height,place_refusal_text(why));
       return fail(3,"Add accepts the place free_place found",seed,step);
      }
      ok=true;
     }
     break;
    }
    case StandStart:{
     const auto all=now.points.snapshot();
     if(all.empty())break;
     const auto& p=all[rng()%all.size()];
     StartPlace place;
     if(stand_start_point(now.objects,p.x+pw/2+U(-200,200),p.y+ph/2+U(-150,150),place,pw,ph))
      ok=move_checkpoint(now.points,p.id,place.x,place.y);
     break;
    }
    case NextStart:{
     StartPlace place;
     if(now.points.size()<8&&next_start_place(now.objects,now.points,place,pw,ph))
      ok=add_checkpoint(now.points,next_checkpoint_id(now.points),place.x,place.y);
     break;
    }
    case Undo:{
     ok=history.undo(now);
     if(ok!=!undo_model.empty())return fail(4,"undo is offered exactly when a step was recorded",seed,step);
     if(ok){
      if(!same(now,undo_model.back()))return fail(5,"undo gives back the state before the step",seed,step);
      redo_model.push_back(before);undo_model.pop_back();
     }
     break;
    }
    case Redo:{
     ok=history.redo(now);
     if(ok!=!redo_model.empty())return fail(6,"redo is offered exactly when a step was undone",seed,step);
     if(ok){
      if(!same(now,redo_model.back()))return fail(7,"redo gives back the state undo left",seed,step);
      undo_model.push_back(before);redo_model.pop_back();
     }
     break;
    }
   }
   (ok?accepted:refused)[action]++;
   if(!ok&&!same(now,before)){
    std::printf("  action: %s\n",action_name(action));
    return fail(8,"a refused action leaves the stage exactly as it was",seed,step);
   }
   if(ok&&action!=Undo&&action!=Redo){
    history.record(before);
    undo_model.push_back(before);
    if(undo_model.size()>16)undo_model.erase(undo_model.begin());
    redo_model.clear();
   }
   if(!sound(now.objects,now.points)){
    std::printf("  action: %s\n",action_name(action));
    return fail(9,"ids stay unique, every number finite and every box non-empty",seed,step);
   }
   const auto check=check_stage(now.objects,now.points,pw,ph);
   if(!check.playable()){
    std::printf("  action: %s -> stage %ls (ids %llu, %llu)\n",action_name(action),problem_text(check.problem),
                static_cast<unsigned long long>(check.id),static_cast<unsigned long long>(check.other_id));
    return fail(10,"a playable stage stays playable after every editor action",seed,step);
   }
   // And Play can load it.
   if(step%50==49){
    StagePlay play;
    if(!play.load(now.objects,now.points))return fail(11,"Play loads every stage the editor leaves",seed,step);
   }
  }
 }
 if(stages<300)return fail(12,"300 playable random stages");
 std::printf("%u stages, %u actions\n",stages,steps);
 for(int a=0;a<ActionCount;++a)std::printf("  %-30s accepted %6u refused %6u\n",action_name(a),accepted[a],refused[a]);
 // The run must actually exercise each action both ways.
 for(int a=0;a<ActionCount;++a)
  if(accepted[a]<20)return fail(13,"each action accepted at least 20 times");
 return 0;
}
