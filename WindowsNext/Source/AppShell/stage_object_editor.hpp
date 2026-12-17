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
