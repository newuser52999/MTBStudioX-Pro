#pragma once
#include "../Core/stage_checkpoint.hpp"
#include "../Core/stage_objects.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <utility>
#include <vector>
// Editing the interactive stage kept in the project: the parts worth testing
// without a window. One number carries the kind's own setting, so the editor
// needs a single extra field: a door's key, a hazard's damage a second, or a
// breakable's strength.
namespace mtb::app::stage_edit {
inline constexpr unsigned default_detail(stage::ObjectKind kind){
 switch(kind){
  case stage::ObjectKind::Door:return 0;       // no key: opens on contact
  case stage::ObjectKind::Hazard:return 25;    // damage a second
  case stage::ObjectKind::Destructible:return 50;
  default:return 0;
 }
}
// The field's meaning for this kind, or nullptr when it has none.
inline const wchar_t* detail_label(stage::ObjectKind kind){
 switch(kind){
  case stage::ObjectKind::Door:return L"Key (pickup id, 0 for none)";
  case stage::ObjectKind::Hazard:return L"Damage a second";
  case stage::ObjectKind::Destructible:return L"Strength";
  case stage::ObjectKind::Platform:return L"Lift speed (0 stays put)";
  default:return nullptr;
 }
}
inline unsigned detail_of(const stage::InteractiveObject& object){
 switch(object.kind){
  case stage::ObjectKind::Door:return static_cast<unsigned>(object.required_key);
  case stage::ObjectKind::Hazard:return static_cast<unsigned>(object.damage_per_second);
  case stage::ObjectKind::Destructible:return object.health;
  case stage::ObjectKind::Platform:return static_cast<unsigned>(object.speed+0.5);
  default:return 0;
 }
}
inline std::uint64_t next_object_id(const stage::InteractiveStage& stage){
 std::uint64_t id=1;while(stage.find(id))++id;return id;
}
inline std::uint64_t next_checkpoint_id(const stage::StageCheckpointSystem& points){
 std::uint64_t id=1;
 for(const auto& point:points.snapshot())if(point.id>=id)id=point.id+1;
 return id;
}
// Where a lift travels to from where it is placed; it returns along the same path.
struct LiftPath { double end_x=0,end_y=0; };
// Adds one object with its kind's own setting applied. A platform with a speed
// becomes a lift between its place and `path`.
inline bool add_object(stage::InteractiveStage& stage,std::uint64_t id,stage::ObjectKind kind,
                       const scene2d::Bounds& bounds,unsigned detail,const LiftPath* path=nullptr){
 if(!id||stage.find(id))return false;
 stage::InteractiveObject object;
 object.visual.id=id;object.visual.bounds=bounds;object.kind=kind;
 if(kind==stage::ObjectKind::Destructible){
  if(!detail)return false;
  object.health=detail;
 }
 if(!stage.add(object))return false;
 bool configured=true;
 if(kind==stage::ObjectKind::Hazard)configured=stage.configure_hazard(id,detail?detail:1,0,0);
 else if(kind==stage::ObjectKind::Door)configured=stage.configure_door(id,detail!=0,detail);
 else if(kind==stage::ObjectKind::Platform&&detail){
  // A lift needs somewhere to go other than where it is.
  configured=path&&(path->end_x!=bounds.x||path->end_y!=bounds.y)&&
             stage.configure_platform(id,bounds.x,bounds.y,path->end_x,path->end_y,detail,true);
 }
 if(!configured)stage.remove(id);
 return configured;
}
// Replaces an object, keeping its id so a stage can be edited in place. The old
// object is restored when the new one is rejected.
inline bool replace_object(stage::InteractiveStage& stage,std::uint64_t id,stage::ObjectKind kind,
                           const scene2d::Bounds& bounds,unsigned detail,const LiftPath* path=nullptr){
 const auto* existing=stage.find(id);
 if(!existing)return false;
 const auto previous=*existing;
 if(!stage.remove(id))return false;
 if(add_object(stage,id,kind,bounds,detail,path))return true;
 stage.add(previous);
 return false;
}
// Removes a start point, keeping one active so a stage still has somewhere to
// start from.
inline bool remove_checkpoint(stage::StageCheckpointSystem& points,std::uint64_t id){
 if(!points.remove(id))return false;
 if(points.active_id())return true;
 const auto remaining=points.snapshot();
 return remaining.empty()||points.activate(remaining.front().id);
}
// Adds a start point, making the first one the active one.
inline bool add_checkpoint(stage::StageCheckpointSystem& points,std::uint64_t id,double x,double y){
 const bool first=points.snapshot().empty();
 if(!points.add(id,x,y))return false;
 return !first||points.activate(id);
}

// What is wrong with a stage, in the order a person would fix it. A stage with
// no problems can be played.
enum class StageProblem {
 None,NoGround,NoStartPoint,StartPointInSolid,StartPointOffGround,DoorKeyMissing,ObjectsOverlap
};
struct StageCheck {
 StageProblem problem=StageProblem::None;
 std::uint64_t id=0,other_id=0; // the objects or start point involved
 bool playable()const{return problem==StageProblem::None;}
};
inline const wchar_t* problem_text(StageProblem problem){
 switch(problem){
  case StageProblem::NoGround:return L"needs ground or a platform to stand on";
  case StageProblem::NoStartPoint:return L"needs a start point";
  case StageProblem::StartPointInSolid:return L"has a start point inside ground, a closed door or a breakable";
  case StageProblem::StartPointOffGround:return L"has a start point with nothing below it";
  case StageProblem::DoorKeyMissing:return L"has a door whose key is not a pickup in this stage";
  case StageProblem::ObjectsOverlap:return L"has two solid objects in the same place";
  case StageProblem::None:return L"is ready to play";
 }
 return L"is ready to play";
}
// Player-sized box standing on a surface, used to judge start points.
inline scene2d::Bounds player_box(double x,double y,double width=24,double height=48){
 return {x,y,width,height};
}
inline StageCheck check_stage(const stage::InteractiveStage& objects,
                              const stage::StageCheckpointSystem& points,
                              double player_width=24,double player_height=48){
 auto solid=[](const stage::InteractiveObject& object){
  return object.enabled&&object.visual.collidable&&
   (object.kind==stage::ObjectKind::Static||object.kind==stage::ObjectKind::Platform);
 };
 // What a body cannot walk into: ground, a door that is not open yet and an
 // unbroken breakable. Collision only pushes a body out of something it moved
 // into, so a player who starts inside one of these walks straight through it,
 // past a locked door without its key.
 auto blocking=[&objects](const stage::InteractiveObject& object){
  if(!object.enabled||!object.visual.collidable)return false;
  if(object.kind==stage::ObjectKind::Door)return !objects.door_passable(object.visual.id);
  return object.kind==stage::ObjectKind::Static||object.kind==stage::ObjectKind::Destructible;
 };
 bool ground=false;
 for(const auto& object:objects.objects())if(solid(object))ground=true;
 if(!ground)return {StageProblem::NoGround};

 // Two solid objects in the same place make collision ambiguous.
 const auto& all=objects.objects();
 for(std::size_t i=0;i<all.size();++i)for(std::size_t j=i+1;j<all.size();++j){
  if(!solid(all[i])||!solid(all[j]))continue;
  if(all[i].visual.bounds.intersects(all[j].visual.bounds))
   return {StageProblem::ObjectsOverlap,all[i].visual.id,all[j].visual.id};
 }

 // A locked door needs a pickup carrying its key somewhere in the stage.
 for(const auto& door:all){
  if(door.kind!=stage::ObjectKind::Door||!door.required_key)continue;
  bool keyed=false;
  for(const auto& pickup:all)
   if(pickup.kind==stage::ObjectKind::Pickup&&pickup.visual.id==door.required_key)keyed=true;
  if(!keyed)return {StageProblem::DoorKeyMissing,door.visual.id,door.required_key};
 }

 const auto snapshot=points.snapshot();
 if(snapshot.empty())return {StageProblem::NoStartPoint};
 for(const auto& point:snapshot){
  const auto box=player_box(point.x,point.y,player_width,player_height);
  for(const auto& object:all)
   if(blocking(object)&&object.visual.bounds.intersects(box))
    return {StageProblem::StartPointInSolid,point.id,object.visual.id};
  // Something solid within a short fall below the start point.
  const scene2d::Bounds below{point.x,point.y+player_height,player_width,player_height*4};
  bool supported=false;
  for(const auto& object:all)if(solid(object)&&object.visual.bounds.intersects(below))supported=true;
  if(!supported)return {StageProblem::StartPointOffGround,point.id};
 }
 return {};
}
// ---- Editing controls: move, duplicate, grid snap, start points, undo ----

// Rounds a stage coordinate to the nearest grid line. A step of 0 or 1 leaves
// whole numbers alone, so the grid can be switched off.
inline double snap(double value,unsigned step){
 if(step<=1||!std::isfinite(value))return value;
 return std::round(value/step)*step;
}
// Moves an object by (dx, dy), carrying a lift's path with it. Every other
// setting (key, damage, strength, speed) is kept. The object is left as it was
// when the move is refused.
inline bool move_object(stage::InteractiveStage& stage,std::uint64_t id,double dx,double dy){
 const auto* existing=stage.find(id);
 if(!existing||!std::isfinite(dx)||!std::isfinite(dy))return false;
 if(std::abs(existing->visual.bounds.x+dx)>100000||std::abs(existing->visual.bounds.y+dy)>100000)return false;
 auto moved=*existing;
 moved.visual.bounds.x+=dx;moved.visual.bounds.y+=dy;
 moved.previous_x+=dx;moved.previous_y+=dy;
 moved.start_x+=dx;moved.start_y+=dy;moved.end_x+=dx;moved.end_y+=dy;
 // Rebuilt in the same order, so the editor's list keeps its place.
 stage::InteractiveStage rebuilt;
 for(const auto& object:stage.objects())
  if(!rebuilt.add(object.visual.id==id?moved:object))return false;
 stage=std::move(rebuilt);
 return true;
}
// True when (x, y) already sits on the grid, so snapping would change nothing
// and should not add an undo step.
inline bool on_grid(double x,double y,unsigned step){
 return snap(x,step)==x&&snap(y,step)==y;
}
// Places an object's top-left corner on the grid.
inline bool snap_object(stage::InteractiveStage& stage,std::uint64_t id,unsigned step){
 const auto* existing=stage.find(id);
 if(!existing)return false;
 const auto& box=existing->visual.bounds;
 return move_object(stage,id,snap(box.x,step)-box.x,snap(box.y,step)-box.y);
}
// Copies an object beside the original with every setting, returning the new
// id (0 when refused). A copied pickup gets its own id, so doors keyed to the
// original still need the original.
inline std::uint64_t duplicate_object(stage::InteractiveStage& stage,std::uint64_t id,double dx,double dy){
 const auto* existing=stage.find(id);
 if(!existing||!std::isfinite(dx)||!std::isfinite(dy))return 0;
 auto copy=*existing;
 const auto new_id=next_object_id(stage);
 copy.visual.id=new_id;
 if(!stage.add(copy))return 0;
 if(dx==0&&dy==0)return new_id;
 if(move_object(stage,new_id,dx,dy))return new_id;
 stage.remove(new_id);
 return 0;
}
// Moves a start point, keeping whether it is the active one.
inline bool move_checkpoint(stage::StageCheckpointSystem& points,std::uint64_t id,double x,double y){
 if(!std::isfinite(x)||!std::isfinite(y)||std::abs(x)>100000||std::abs(y)>100000)return false;
 auto states=points.snapshot();
 bool found=false;
 for(auto& point:states)if(point.id==id){point.x=x;point.y=y;found=true;}
 return found&&points.restore(states,points.active_id());
}
// Makes this start point the one a play test begins from.
inline bool make_checkpoint_active(stage::StageCheckpointSystem& points,std::uint64_t id){
 return points.activate(id);
}

// ---- Standing a start point on the ground ----
struct StartPlace { double x=0,y=0; }; // top-left of the player, as a start point keeps it

// Where a start point stands when it is let go with the middle of the player at
// (centre_x, centre_y): on the first ground or platform there or below, moved
// sideways by up to a player's width to clear a wall. False when there is
// nothing to stand on, no room, or only a hazard. A place found here always
// passes check_stage.
inline bool stand_start_point(const stage::InteractiveStage& objects,double centre_x,double centre_y,
                              StartPlace& out,double width=24,double height=48){
 if(!std::isfinite(centre_x)||!std::isfinite(centre_y))return false;
 const auto& all=objects.objects();
 auto standable=[](const stage::InteractiveObject& o){
  return o.enabled&&o.visual.collidable&&
   (o.kind==stage::ObjectKind::Static||o.kind==stage::ObjectKind::Platform);
 };
 auto room=[&](double x,double y){
  if(std::abs(x)>100000||std::abs(y)>100000)return false;
  const auto box=player_box(x,y,width,height);
  for(const auto& o:all){
   if(!o.enabled||!o.visual.collidable||!o.visual.bounds.intersects(box))continue;
   if(o.kind==stage::ObjectKind::Static||o.kind==stage::ObjectKind::Destructible||
      o.kind==stage::ObjectKind::Hazard)return false;
   if(o.kind==stage::ObjectKind::Door&&!objects.door_passable(o.visual.id))return false;
  }
  return true;
 };
 // Surfaces under the middle of the player, the highest first.
 std::vector<const stage::InteractiveObject*> under;
 for(const auto& o:all){
  const auto& b=o.visual.bounds;
  if(standable(o)&&b.x<=centre_x&&centre_x<=b.x+b.width&&b.y+b.height>centre_y)under.push_back(&o);
 }
 std::stable_sort(under.begin(),under.end(),[](const auto* a,const auto* b){return a->visual.bounds.y<b->visual.bounds.y;});
 const double left=centre_x-width/2;
 for(const auto* o:under){
  const auto& b=o->visual.bounds;
  for(double shift=0;shift<=width;++shift)for(const double x:{left-shift,left+shift}){
   if(x<b.x+b.width&&b.x<x+width&&room(x,b.y-height)){out={x,b.y-height};return true;}
  }
  // A dip narrower than the player: stand across it, on its edge.
  double edge=b.y;bool found=false;
  for(const auto& other:all){
   const auto& e=other.visual.bounds;
   if(!standable(other)||e.x>=left+width||left>=e.x+e.width||e.y>=b.y||b.y-e.y>height)continue;
   if(room(left,e.y-height)&&(!found||e.y>edge)){edge=e.y;found=true;}
  }
  if(found){out={left,edge-height};return true;}
 }
 return false;
}
// A place for one more start point, beside the newest one: to its right where
// there is room, otherwise to its left, and never on top of another.
inline bool next_start_place(const stage::InteractiveStage& objects,const stage::StageCheckpointSystem& points,
                             StartPlace& out,double width=24,double height=48){
 const auto existing=points.snapshot();
 if(existing.empty())return false;
 const auto& from=existing.back();
 double low=from.x,high=from.x;
 for(const auto& o:objects.objects()){
  low=(std::min)(low,o.visual.bounds.x);
  high=(std::max)(high,o.visual.bounds.x+o.visual.bounds.width);
 }
 // At most 512 places a side, however wide the stage is.
 const double step=(std::max)(width*2,(high-low)/512);
 for(const double side:{1.0,-1.0})
  for(double x=from.x+side*step;x>=low-width&&x<=high;x+=side*step){
   StartPlace place;
   if(!stand_start_point(objects,x+width/2,from.y+height/2,place,width,height))continue;
   bool taken=false;
   for(const auto& point:existing)
    if(player_box(point.x,point.y,width,height).intersects(player_box(place.x,place.y,width,height)))taken=true;
   if(!taken){out=place;return true;}
  }
 return false;
}

// ---- Placing, moving and resizing objects by hand ----
// Why a drop or resize was refused; the stage is left as it was.
enum class PlaceRefusal { None,NoObject,BadPlace,TooSmall,OverlapsSolid,CoversStartPoint,LeavesStartPointFloating,
                          NotALift,NoTravel,PathBlocked,NotADoor,NotAPickup,KeyInUse };
inline const wchar_t* place_refusal_text(PlaceRefusal why){
 switch(why){
  case PlaceRefusal::NoObject:return L"that object is no longer in the stage";
  case PlaceRefusal::BadPlace:return L"that place is off the stage";
  case PlaceRefusal::TooSmall:return L"it would be too small to see or touch";
  case PlaceRefusal::OverlapsSolid:return L"it would be inside other ground or a platform";
  case PlaceRefusal::CoversStartPoint:return L"it would cover a start point";
  case PlaceRefusal::LeavesStartPointFloating:return L"a start point would be left with nothing below it";
  case PlaceRefusal::NotALift:return L"only a moving platform has an end point";
  case PlaceRefusal::NoTravel:return L"a lift needs somewhere to go other than where it starts";
  case PlaceRefusal::PathBlocked:return L"its path would run through other ground";
  case PlaceRefusal::NotADoor:return L"only a door takes a key";
  case PlaceRefusal::NotAPickup:return L"a key must be a pickup in this stage";
  case PlaceRefusal::KeyInUse:return L"a locked door needs it as its key";
  case PlaceRefusal::None:return L"it fits";
 }
 return L"it fits";
}
inline constexpr double min_object_size=4;
inline constexpr double max_object_size=100000;

namespace place_detail {
inline bool solid(const stage::InteractiveObject& o){
 return o.enabled&&o.visual.collidable&&(o.kind==stage::ObjectKind::Static||o.kind==stage::ObjectKind::Platform);
}
// What a player starting there could not get out of, or would be hurt by.
inline bool covers_start(const stage::InteractiveStage& objects,const stage::InteractiveObject& o){
 if(!o.enabled||!o.visual.collidable)return false;
 if(o.kind==stage::ObjectKind::Door)return !objects.door_passable(o.visual.id);
 return o.kind==stage::ObjectKind::Static||o.kind==stage::ObjectKind::Destructible||o.kind==stage::ObjectKind::Hazard;
}
inline bool supported(const stage::InteractiveStage& objects,const stage::CheckpointState& p,
                      double width,double height){
 const scene2d::Bounds below{p.x,p.y+height,width,height*4};  // as check_stage judges it
 for(const auto& o:objects.objects())if(solid(o)&&o.visual.bounds.intersects(below))return true;
 return false;
}
// The problem `candidate` (already in `after`) brings to the stage; problems
// the stage had before, elsewhere, do not count against it.
inline PlaceRefusal new_problem(const stage::InteractiveStage& before,const stage::InteractiveStage& after,
                                const stage::StageCheckpointSystem& points,const stage::InteractiveObject& candidate,
                                double width,double height){
 const auto& box=candidate.visual.bounds;
 if(solid(candidate))
  for(const auto& o:after.objects())
   if(o.visual.id!=candidate.visual.id&&solid(o)&&o.visual.bounds.intersects(box))return PlaceRefusal::OverlapsSolid;
 const auto starts=points.snapshot();
 if(covers_start(after,candidate))
  for(const auto& p:starts)if(player_box(p.x,p.y,width,height).intersects(box))return PlaceRefusal::CoversStartPoint;
 for(const auto& p:starts)
  if(supported(before,p,width,height)&&!supported(after,p,width,height))return PlaceRefusal::LeavesStartPointFloating;
 return PlaceRefusal::None;
}
inline bool sane_box(double x,double y,double width,double height){
 return std::isfinite(x)&&std::isfinite(y)&&std::isfinite(width)&&std::isfinite(height)&&
  std::abs(x)<=max_object_size&&std::abs(y)<=max_object_size&&width<=max_object_size&&height<=max_object_size;
}
}

// Puts an object's top-left corner at (x, y) with the given size, as dragging
// or resizing it in a view does. A lift's path moves with it. Every other
// setting is kept, and so is its place in the list. Refused, changing nothing,
// when the object would bring a new problem: solid ground inside other ground,
// a wall, closed door, breakable or hazard over a start point, or a start point
// left floating. So a stage that could be played before still can.
inline PlaceRefusal place_object(stage::InteractiveStage& stage,const stage::StageCheckpointSystem& points,
                                 std::uint64_t id,double x,double y,double width,double height,
                                 double player_width=24,double player_height=48){
 const auto* existing=stage.find(id);
 if(!existing)return PlaceRefusal::NoObject;
 if(!place_detail::sane_box(x,y,width,height))return PlaceRefusal::BadPlace;
 if(width<min_object_size||height<min_object_size)return PlaceRefusal::TooSmall;
 auto placed=*existing;
 const double dx=x-placed.visual.bounds.x,dy=y-placed.visual.bounds.y;
 placed.visual.bounds={x,y,width,height};
 placed.previous_x+=dx;placed.previous_y+=dy;
 placed.start_x+=dx;placed.start_y+=dy;placed.end_x+=dx;placed.end_y+=dy;
 stage::InteractiveStage rebuilt;
 for(const auto& o:stage.objects())
  if(!rebuilt.add(o.visual.id==id?placed:o))return PlaceRefusal::BadPlace;
 const auto why=place_detail::new_problem(stage,rebuilt,points,placed,player_width,player_height);
 if(why!=PlaceRefusal::None)return why;
 stage=std::move(rebuilt);
 return PlaceRefusal::None;
}

// ---- A lift's end point and a door's key, dragged in a view ----
namespace place_detail {
// True when a box of `box`'s size, sliding in a straight line from `box` by
// (dx, dy), touches the inside of `other` anywhere along the way: the segment
// against `other` grown by the box, judged slab by slab. Touching edges do not
// count, as with Bounds::intersects.
inline bool sweep_hits(const scene2d::Bounds& box,double dx,double dy,const scene2d::Bounds& other){
 if(box.width<=0||box.height<=0||other.width<=0||other.height<=0)return false;
 double enter=0,leave=1;
 auto slab=[&](double from,double delta,double low,double high){
  // Open interval (low, high) for the box's corner.
  if(delta==0)return low<from&&from<high;
  double a=(low-from)/delta,b=(high-from)/delta;
  if(a>b)std::swap(a,b);
  enter=(std::max)(enter,a);leave=(std::min)(leave,b);
  return enter<leave;
 };
 return slab(box.x,dx,other.x-box.width,other.x+other.width)&&
        slab(box.y,dy,other.y-box.height,other.y+other.height);
}
// Ground that stays where it is: what a lift must not pass through.
inline bool fixed_solid(const stage::InteractiveObject& o){
 return solid(o)&&!(o.kind==stage::ObjectKind::Platform&&o.speed>0);
}
inline std::vector<std::uint64_t> path_blockers(const stage::InteractiveStage& objects,const stage::InteractiveObject& lift,
                                                double end_x,double end_y){
 std::vector<std::uint64_t> hit;
 const scene2d::Bounds from{lift.start_x,lift.start_y,lift.visual.bounds.width,lift.visual.bounds.height};
 for(const auto& o:objects.objects())
  if(o.visual.id!=lift.visual.id&&fixed_solid(o)&&sweep_hits(from,end_x-lift.start_x,end_y-lift.start_y,o.visual.bounds))
   hit.push_back(o.visual.id);
 return hit;
}
}
// Where a lift's box is at the far end of its path.
inline scene2d::Bounds lift_end_box(const stage::InteractiveObject& lift){
 return {lift.end_x,lift.end_y,lift.visual.bounds.width,lift.visual.bounds.height};
}
inline bool is_lift(const stage::InteractiveObject& o){
 return o.kind==stage::ObjectKind::Platform&&o.speed>0;
}
// Sets where a lift travels to, as dragging its end in a view does: (x, y) is
// the top-left of the lift at that end. Its speed, place, list position and
// the way it returns are kept, and it starts its trip again from where it is
// placed. Refused, changing nothing, for anything but a moving platform, an
// end where it starts, or a path that would run through ground it did not
// already pass through (so an old stage whose lift crosses ground can still
// be edited, but no new crossing is made).
inline PlaceRefusal place_lift_end(stage::InteractiveStage& stage,std::uint64_t id,double x,double y){
 const auto* existing=stage.find(id);
 if(!existing)return PlaceRefusal::NoObject;
 if(!is_lift(*existing))return PlaceRefusal::NotALift;
 if(!place_detail::sane_box(x,y,existing->visual.bounds.width,existing->visual.bounds.height))return PlaceRefusal::BadPlace;
 const auto& lift=*existing;
 if(x==lift.start_x&&y==lift.start_y)return PlaceRefusal::NoTravel;
 const auto before=place_detail::path_blockers(stage,lift,lift.end_x,lift.end_y);
 for(const auto other:place_detail::path_blockers(stage,lift,x,y))
  if(std::find(before.begin(),before.end(),other)==before.end())return PlaceRefusal::PathBlocked;
 auto changed=lift;
 changed.end_x=x;changed.end_y=y;
 changed.progress=0;changed.returning=lift.returning;
 changed.visual.bounds.x=lift.start_x;changed.visual.bounds.y=lift.start_y;
 changed.previous_x=lift.start_x;changed.previous_y=lift.start_y;
 stage::InteractiveStage rebuilt;
 for(const auto& o:stage.objects())
  if(!rebuilt.add(o.visual.id==id?changed:o))return PlaceRefusal::BadPlace;
 stage=std::move(rebuilt);
 return PlaceRefusal::None;
}
// The pickup under (x, y), the one drawn last when they overlap; 0 for none.
inline std::uint64_t pickup_at(const stage::InteractiveStage& stage,double x,double y){
 const auto& all=stage.objects();
 for(auto it=all.rbegin();it!=all.rend();++it){
  const auto& b=it->visual.bounds;
  if(it->kind==stage::ObjectKind::Pickup&&b.x<=x&&x<=b.x+b.width&&b.y<=y&&y<=b.y+b.height)return it->visual.id;
 }
 return 0;
}
// Locks a door to the pickup `key`, as dragging the door's key onto a pickup
// does, or unlocks it with key 0. Doors begin closed, so a door left open in a
// saved stage closes; that is refused when it would then cover a start point.
// Also refused, changing nothing, for anything but a door or a key that is not
// a pickup here.
inline PlaceRefusal set_door_key(stage::InteractiveStage& stage,const stage::StageCheckpointSystem& points,
                                 std::uint64_t door,std::uint64_t key,
                                 double player_width=24,double player_height=48){
 const auto* existing=stage.find(door);
 if(!existing)return PlaceRefusal::NoObject;
 if(existing->kind!=stage::ObjectKind::Door)return PlaceRefusal::NotADoor;
 if(key){
  const auto* pickup=stage.find(key);
  if(!pickup||pickup->kind!=stage::ObjectKind::Pickup)return PlaceRefusal::NotAPickup;
 }
 auto after=stage;
 if(!after.configure_door(door,key!=0,key,existing->door_speed))return PlaceRefusal::BadPlace;
 if(!place_detail::covers_start(stage,*existing)&&place_detail::covers_start(after,*after.find(door)))
  for(const auto& p:points.snapshot())
   if(player_box(p.x,p.y,player_width,player_height).intersects(existing->visual.bounds))return PlaceRefusal::CoversStartPoint;
 stage=std::move(after);
 return PlaceRefusal::None;
}

// The size a new object of this kind gets, and where it sits: ground and
// platforms beside the stage, everything else on the ground.
inline scene2d::Bounds default_size(stage::ObjectKind kind){
 switch(kind){
  case stage::ObjectKind::Static:return {0,0,128,32};
  case stage::ObjectKind::Platform:return {0,0,128,16};
  case stage::ObjectKind::Door:return {0,0,24,72};
  case stage::ObjectKind::Destructible:return {0,0,32,32};
  case stage::ObjectKind::Hazard:return {0,0,32,12};
  case stage::ObjectKind::Pickup:return {0,0,20,20};
 }
 return {0,0,32,32};
}
// Finds a free place near x = near_x for one more object of this kind, sized
// by default_size, that place_object would accept: ground continues the
// stage at the same height past its right end; a platform floats a jump above
// the ground; a door, breakable, hazard or pickup stands on the ground. Tries
// nearer places first, at most a few thousand.
inline bool free_place(const stage::InteractiveStage& objects,const stage::StageCheckpointSystem& points,
                       stage::ObjectKind kind,double near_x,scene2d::Bounds& out,
                       double player_width=24,double player_height=48){
 if(!std::isfinite(near_x))return false;
 auto box=default_size(kind);
 const auto& all=objects.objects();
 // Trial: add it with a free id and judge it as place_object does.
 auto fits=[&](double x,double y){
  if(!place_detail::sane_box(x,y,box.width,box.height))return false;
  stage::InteractiveObject o;
  o.visual.id=next_object_id(objects);o.kind=kind;o.visual.bounds={x,y,box.width,box.height};
  stage::InteractiveStage after=objects;
  if(!after.add(o))return false;
  return place_detail::new_problem(objects,after,points,o,player_width,player_height)==PlaceRefusal::None;
 };
 if(kind==stage::ObjectKind::Static){
  double right=0,top=400;bool any=false;
  for(const auto& o:all){
   if(!place_detail::solid(o))continue;
   const double r=o.visual.bounds.x+o.visual.bounds.width;
   if(!any||r>right||(r==right&&o.visual.bounds.y<top)){right=r;top=o.visual.bounds.y;any=true;}
  }
  const double x=any?right:std::round(near_x-box.width/2);
  for(int step=0;step<64;++step)if(fits(x+step*box.width,top)){out={x+step*box.width,top,box.width,box.height};return true;}
  return false;
 }
 // Tops of ground under it, highest first. Something standing needs ground
 // under its whole width; a platform, under its middle.
 const bool floating=kind==stage::ObjectKind::Platform;
 auto surfaces=[&](double x){
  std::vector<double> tops;
  for(const auto& o:all){
   const auto& b=o.visual.bounds;
   const bool under=floating?b.x<=x+box.width/2&&x+box.width/2<=b.x+b.width:b.x<=x&&x+box.width<=b.x+b.width;
   if(place_detail::solid(o)&&under)tops.push_back(b.y);
  }
  std::sort(tops.begin(),tops.end());
  return tops;
 };
 double low=near_x,high=near_x;
 for(const auto& o:all){low=(std::min)(low,o.visual.bounds.x);high=(std::max)(high,o.visual.bounds.x+o.visual.bounds.width);}
 const double step=(std::max)(box.width,(high-low)/1024);
 const double lift=floating?player_height*2.5:kind==stage::ObjectKind::Pickup?player_height/2:0;
 for(int i=0;i<2048;++i){
  // near_x, then a step right, a step left, two right, ...
  const double x=std::round(near_x-box.width/2+((i+1)/2)*step*(i%2?1:-1));
  if(x<low-box.width||x>high)continue;
  for(const double top:surfaces(x)){
   const double y=top-box.height-lift;
   if(fits(x,y)){out={x,y,box.width,box.height};return true;}
  }
 }
 return false;
}

// ---- Checked edits for the native editor's fields and buttons ----
// The native stage editor changes objects through number fields and buttons
// (Add, Apply, nudge, snap, duplicate) rather than by dragging. These run the
// same rules as place_object, so either editor leaves a playable stage
// playable. A problem the object already had is not held against it (an old
// stage that already has one can still be edited), but no new kind is made.
namespace place_detail {
// Covering a start point is two problems: being stuck inside (ground, a closed
// door or a breakable: check_stage refuses to play it) and being hurt from the
// first frame (a hazard). They are kept apart so an old hazard over a start
// point that is edited into a wall is not let through as "already covering".
enum : unsigned { problem_overlaps=1,problem_covers=2,problem_hurts=4 };
// What `o`, as it stands in `objects`, does wrong by itself.
inline unsigned own_problems(const stage::InteractiveStage& objects,const stage::StageCheckpointSystem& points,
                             const stage::InteractiveObject& o,double width,double height){
 unsigned found=0;
 const auto& box=o.visual.bounds;
 if(solid(o))
  for(const auto& other:objects.objects())
   if(other.visual.id!=o.visual.id&&solid(other)&&other.visual.bounds.intersects(box)){found|=problem_overlaps;break;}
 if(covers_start(objects,o)){
  const unsigned bit=o.kind==stage::ObjectKind::Hazard?problem_hurts:problem_covers;
  for(const auto& p:points.snapshot())
   if(player_box(p.x,p.y,width,height).intersects(box)){found|=bit;break;}
 }
 return found;
}
// Locked doors whose key is not a pickup in `objects`: check_stage refuses to
// play a stage with one.
inline std::vector<std::uint64_t> keyless_doors(const stage::InteractiveStage& objects){
 std::vector<std::uint64_t> doors;
 for(const auto& o:objects.objects()){
  if(o.kind!=stage::ObjectKind::Door||!o.required_key)continue;
  const auto* key=objects.find(o.required_key);
  if(!key||key->kind!=stage::ObjectKind::Pickup)doors.push_back(o.visual.id);
 }
 return doors;
}
inline std::vector<std::uint64_t> own_blockers(const stage::InteractiveStage& objects,const stage::InteractiveObject& o){
 if(!is_lift(o))return {};
 return path_blockers(objects,o,o.end_x,o.end_y);
}
}
// Runs `edit` on a copy of the stage and keeps the result only when object
// `id` (the one edited, added or copied) brings no new problem: solid inside
// other solid, a wall, closed door, breakable or hazard over a start point, a
// start point left with nothing below it, or a lift path through fixed ground
// it did not already cross, or a locked door left without its key (a door
// keyed to something that is not a pickup, or a key pickup turned into
// something else). `edit` returns false to refuse outright. The stage is
// unchanged unless None is returned.
template<class Edit>
inline PlaceRefusal checked_edit(stage::InteractiveStage& stage,const stage::StageCheckpointSystem& points,
                                 std::uint64_t id,Edit&& edit,double player_width=24,double player_height=48){
 auto after=stage;
 if(!edit(after))return PlaceRefusal::BadPlace;
 const auto* changed=after.find(id);
 if(!changed)return PlaceRefusal::NoObject;
 const auto* previous=stage.find(id);
 const unsigned had=previous?place_detail::own_problems(stage,points,*previous,player_width,player_height):0;
 const unsigned has=place_detail::own_problems(after,points,*changed,player_width,player_height)&~had;
 if(has&place_detail::problem_overlaps)return PlaceRefusal::OverlapsSolid;
 if(has&(place_detail::problem_covers|place_detail::problem_hurts))return PlaceRefusal::CoversStartPoint;
 for(const auto& p:points.snapshot())
  if(place_detail::supported(stage,p,player_width,player_height)&&!place_detail::supported(after,p,player_width,player_height))
   return PlaceRefusal::LeavesStartPointFloating;
 const auto old_blockers=previous?place_detail::own_blockers(stage,*previous):std::vector<std::uint64_t>{};
 for(const auto other:place_detail::own_blockers(after,*changed))
  if(std::find(old_blockers.begin(),old_blockers.end(),other)==old_blockers.end())return PlaceRefusal::PathBlocked;
 const auto old_keyless=place_detail::keyless_doors(stage);
 for(const auto door:place_detail::keyless_doors(after))
  if(std::find(old_keyless.begin(),old_keyless.end(),door)==old_keyless.end())
   return door==id?PlaceRefusal::NotAPickup:PlaceRefusal::KeyInUse;
 stage=std::move(after);
 return PlaceRefusal::None;
}
// Apply from the fields: kind, box, setting and lift path at once, keeping the
// object's id and its place in the list.
inline PlaceRefusal edit_object(stage::InteractiveStage& stage,const stage::StageCheckpointSystem& points,
                                std::uint64_t id,stage::ObjectKind kind,const scene2d::Bounds& bounds,unsigned detail,
                                const LiftPath* path=nullptr,double player_width=24,double player_height=48){
 if(!stage.find(id))return PlaceRefusal::NoObject;
 if(!place_detail::sane_box(bounds.x,bounds.y,bounds.width,bounds.height))return PlaceRefusal::BadPlace;
 if(bounds.width<min_object_size||bounds.height<min_object_size)return PlaceRefusal::TooSmall;
 return checked_edit(stage,points,id,[&](stage::InteractiveStage& s){
  std::vector<std::uint64_t> order;
  for(const auto& o:s.objects())order.push_back(o.visual.id);
  if(!replace_object(s,id,kind,bounds,detail,path))return false;
  stage::InteractiveStage rebuilt;
  for(const auto other:order)if(!rebuilt.add(*s.find(other)))return false;
  s=std::move(rebuilt);
  return true;
 },player_width,player_height);
}
// Add from the fields with the next free id, given back in `id`.
inline PlaceRefusal add_object_checked(stage::InteractiveStage& stage,const stage::StageCheckpointSystem& points,
                                       stage::ObjectKind kind,const scene2d::Bounds& bounds,unsigned detail,
                                       const LiftPath* path,std::uint64_t& id,
                                       double player_width=24,double player_height=48){
 id=0;
 if(!place_detail::sane_box(bounds.x,bounds.y,bounds.width,bounds.height))return PlaceRefusal::BadPlace;
 if(bounds.width<min_object_size||bounds.height<min_object_size)return PlaceRefusal::TooSmall;
 const auto new_id=next_object_id(stage);
 const auto why=checked_edit(stage,points,new_id,[&](stage::InteractiveStage& s){
  return add_object(s,new_id,kind,bounds,detail,path);
 },player_width,player_height);
 if(why==PlaceRefusal::None)id=new_id;
 return why;
}
// Nudge by (dx, dy), or snap to the grid when `snap_step` is above zero.
inline PlaceRefusal move_object_checked(stage::InteractiveStage& stage,const stage::StageCheckpointSystem& points,
                                        std::uint64_t id,double dx,double dy,unsigned snap_step=0,
                                        double player_width=24,double player_height=48){
 if(!stage.find(id))return PlaceRefusal::NoObject;
 return checked_edit(stage,points,id,[&](stage::InteractiveStage& s){
  return snap_step?snap_object(s,id,snap_step):move_object(s,id,dx,dy);
 },player_width,player_height);
}
// Copy beside the original; the copy's id comes back in `copy`.
inline PlaceRefusal duplicate_object_checked(stage::InteractiveStage& stage,const stage::StageCheckpointSystem& points,
                                             std::uint64_t id,double dx,double dy,std::uint64_t& copy,
                                             double player_width=24,double player_height=48){
 copy=0;
 if(!stage.find(id))return PlaceRefusal::NoObject;
 const auto new_id=next_object_id(stage);
 const auto why=checked_edit(stage,points,new_id,[&](stage::InteractiveStage& s){
  return duplicate_object(s,id,dx,dy)==new_id;
 },player_width,player_height);
 if(why==PlaceRefusal::None)copy=new_id;
 return why;
}

// Undo and redo for the stage editor. Call record() with the stage as it was
// just before a change that succeeded. Snapshots are whole copies: a stage
// holds at most a few thousand small objects, so this stays cheap and cannot
// drift out of step with the objects' own rules.
struct StageSnapshot {
 stage::InteractiveStage objects;
 stage::StageCheckpointSystem points;
};
class EditHistory {
 std::deque<StageSnapshot> undo_,redo_;
 std::size_t limit_;
public:
 explicit EditHistory(std::size_t limit=64):limit_(limit?limit:1){}
 void record(StageSnapshot before){
  undo_.push_back(std::move(before));
  if(undo_.size()>limit_)undo_.pop_front();
  redo_.clear();
 }
 bool can_undo()const{return !undo_.empty();}
 bool can_redo()const{return !redo_.empty();}
 std::size_t undo_count()const{return undo_.size();}
 std::size_t redo_count()const{return redo_.size();}
 // Swaps `current` for the previous state; false when there is none.
 bool undo(StageSnapshot& current){
  if(undo_.empty())return false;
  redo_.push_back(std::move(current));
  current=std::move(undo_.back());undo_.pop_back();
  return true;
 }
 bool redo(StageSnapshot& current){
  if(redo_.empty())return false;
  undo_.push_back(std::move(current));
  current=std::move(redo_.back());redo_.pop_back();
  return true;
 }

 // Undo or redo and hand the result to `apply`, which puts it into the open
 // project and returns false when it cannot. On failure `current` and both
 // stacks are put back, so the next undo is still the step the person expects
 // and redo never "restores" what is already on screen.
 template<class Apply> bool undo(StageSnapshot& current,Apply&& apply){
  if(!undo(current))return false;
  if(apply(static_cast<const StageSnapshot&>(current)))return true;
  redo(current);return false;
 }
 template<class Apply> bool redo(StageSnapshot& current,Apply&& apply){
  if(!redo(current))return false;
  if(apply(static_cast<const StageSnapshot&>(current)))return true;
  undo(current);return false;
 }
 // A different project is open: its history does not apply.
 void clear(){undo_.clear();redo_.clear();}
};
}
