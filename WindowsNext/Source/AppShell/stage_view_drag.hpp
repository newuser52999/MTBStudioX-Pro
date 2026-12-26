#pragma once
#include "stage_object_editor.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>
// Dragging in the native stage view: where things are on screen, what a press
// picks up and what letting go does. Free of Win32 so it can be tested; the
// window in stage_view_window.hpp only paints and passes the mouse on. It
// works as the Qt editor's Stage Studio view does (Editor/editor_views.cpp):
// start points first, then the selected lift's end, door's key and corner
// handle, then the topmost object. Every drop goes through the same checked
// rules (place_object, place_lift_end, set_door_key, stand_start_point), so a
// drag can never make a stage that played stop playing.
namespace mtb::app::stage_view {

struct Rect {
 double x=0,y=0,width=0,height=0;
 double right()const{return x+width;}
 double bottom()const{return y+height;}
 bool contains(double px,double py)const{return px>=x&&px<=x+width&&py>=y&&py<=y+height;}
 Rect grown(double by)const{return {x-by,y-by,width+2*by,height+2*by};}
 Rect united(const Rect& o)const{
  const double l=(std::min)(x,o.x),t=(std::min)(y,o.y);
  return {l,t,(std::max)(right(),o.right())-l,(std::max)(bottom(),o.bottom())-t};
 }
};

// screen = world * scale + offset
struct View {
 double scale=1,offset_x=0,offset_y=0;
 double screen_x(double wx)const{return wx*scale+offset_x;}
 double screen_y(double wy)const{return wy*scale+offset_y;}
 double world_x(double sx)const{return (sx-offset_x)/scale;}
 double world_y(double sy)const{return (sy-offset_y)/scale;}
 Rect to_screen(const Rect& r)const{return {screen_x(r.x),screen_y(r.y),r.width*scale,r.height*scale};}
 Rect to_screen(const scene2d::Bounds& b)const{return to_screen(Rect{b.x,b.y,b.width,b.height});}
};

inline Rect player_rect(double x,double y,double pw,double ph){return {x,y,pw,ph};}

// The part of the world shown: every object and start point, with room above
// for jumps. An empty stage shows a default stage-sized area.
inline Rect world_bounds(const stage::InteractiveStage& objects,const std::vector<stage::CheckpointState>& points,
                         double pw,double ph){
 if(objects.objects().empty())return {0,0,1024,512};
 bool first=true;Rect r;
 for(const auto& o:objects.objects()){
  const auto& b=o.visual.bounds;
  if(!std::isfinite(b.x)||!std::isfinite(b.y)||!std::isfinite(b.width)||!std::isfinite(b.height))continue;
  const Rect box{b.x,b.y,(std::max)(0.0,b.width),(std::max)(0.0,b.height)};
  r=first?box:r.united(box);first=false;
 }
 for(const auto& s:points){
  if(!std::isfinite(s.x)||!std::isfinite(s.y))continue;
  const auto box=player_rect(s.x,s.y,pw,ph);
  r=first?box:r.united(box);first=false;
 }
 if(first)return {0,0,1024,512};
 const double above=r.height*0.6+64;
 return {r.x-32,r.y-above,r.width+64,r.height+above+32};
}

// Fits `world` into a width x height window with a 10 pixel margin, centred.
inline View fit(const Rect& world,double width,double height){
 View v;
 const double w=(std::max)(1.0,world.width),h=(std::max)(1.0,world.height);
 const double room_w=(std::max)(1.0,width-20),room_h=(std::max)(1.0,height-20);
 v.scale=(std::min)(room_w/w,room_h/h);
 if(!(v.scale>0)||!std::isfinite(v.scale))v.scale=1;
 v.offset_x=10+(room_w-w*v.scale)/2-world.x*v.scale;
 v.offset_y=10+(room_h-h*v.scale)/2-world.y*v.scale;
 return v;
}

// Grips, in screen pixels, as the Qt view draws them.
inline constexpr double grip_slop=3;    // pressing this close still counts
inline constexpr double drag_distance=4; // pixels before a press becomes a drag
inline Rect corner_handle(const Rect& on_screen){return {on_screen.right()-5,on_screen.bottom()-5,10,10};}
inline Rect end_grip(const stage::InteractiveObject& lift,const View& v){
 const auto e=stage_edit::lift_end_box(lift);
 const double cx=v.screen_x(e.x+e.width/2),cy=v.screen_y(e.y+e.height/2);
 return {cx-6,cy-6,12,12};
}
inline Rect key_grip(const stage::InteractiveObject& door,const View& v){
 const auto& b=door.visual.bounds;
 const double cx=v.screen_x(b.x+b.width/2),top=v.screen_y(b.y);
 return {cx-6,top-22,12,12};
}
// A start point's outline with its flag above, and a little around it, so it
// can be picked on a long stage where it is only a few pixels wide.
inline Rect start_point_target(const stage::CheckpointState& s,const View& v,double pw,double ph){
 const auto r=v.to_screen(player_rect(s.x,s.y,pw,ph));
 return {r.x-4,r.y-18,r.width+8,r.height+22};
}

enum class Part { None,StartPoint,LiftEnd,DoorKey,Corner,Body };
struct Hit { Part part=Part::None; std::uint64_t id=0; };

// What a press at screen (sx, sy) picks up.
inline Hit hit_test(const stage::InteractiveStage& objects,const std::vector<stage::CheckpointState>& points,
                    std::uint64_t selected_object,const View& v,double sx,double sy,double pw,double ph){
 for(auto it=points.rbegin();it!=points.rend();++it)
  if(start_point_target(*it,v,pw,ph).contains(sx,sy))return {Part::StartPoint,it->id};
 if(const auto* o=objects.find(selected_object)){
  if(stage_edit::is_lift(*o)&&end_grip(*o,v).grown(grip_slop).contains(sx,sy))return {Part::LiftEnd,o->visual.id};
  if(o->kind==stage::ObjectKind::Door&&key_grip(*o,v).grown(grip_slop).contains(sx,sy))return {Part::DoorKey,o->visual.id};
  if(corner_handle(v.to_screen(o->visual.bounds)).grown(grip_slop).contains(sx,sy))return {Part::Corner,o->visual.id};
 }
 const double wx=v.world_x(sx),wy=v.world_y(sy);
 const auto& all=objects.objects();
 for(auto it=all.rbegin();it!=all.rend();++it){
  const auto& b=it->visual.bounds;
  if(wx>=b.x&&wx<=b.x+b.width&&wy>=b.y&&wy<=b.y+b.height)return {Part::Body,it->visual.id};
 }
 return {};
}

// What letting go did.
enum class Outcome { Nothing,Changed,Refused };
struct Drop {
 Outcome outcome=Outcome::Nothing;
 Part part=Part::None;
 std::uint64_t id=0;          // the object or start point that was held
 stage_edit::PlaceRefusal why=stage_edit::PlaceRefusal::None;
 bool no_ground=false;        // a start point let go where nobody can stand
};
inline const wchar_t* drop_text(const Drop& d){
 if(d.outcome!=Outcome::Refused)return L"";
 if(d.no_ground)return L"the player cannot stand there";
 return stage_edit::place_refusal_text(d.why);
}

// One press, drag and release. The view keeps one and passes it the mouse.
class Drag {
 Hit held_{};
 bool dragging_=false;
 double press_sx_=0,press_sy_=0;
 double grab_x_=0,grab_y_=0;       // world point pressed, or middle - pressed for a start point
 Rect from_{},to_{};               // object box, or a lift's end box
 double middle_x_=0,middle_y_=0;   // start point: middle of the player
 double key_x_=0,key_y_=0;         // door key: where it is held
 double pw_=24,ph_=48;
public:
 std::uint64_t selected_object=0,selected_point=0;

 bool active()const{return held_.part!=Part::None;}
 bool dragging()const{return dragging_;}
 const Hit& held()const{return held_;}
 const Rect& target()const{return to_;}
 double middle_x()const{return middle_x_;}
 double middle_y()const{return middle_y_;}
 double key_x()const{return key_x_;}
 double key_y()const{return key_y_;}
 void cancel(){held_={};dragging_=false;}

 // A left press. Selects what is under it (nothing: clears the selection).
 Hit press(const stage::InteractiveStage& objects,const stage::StageCheckpointSystem& points,
           const View& v,double sx,double sy,double pw,double ph){
  cancel();pw_=pw;ph_=ph;
  const auto snap=points.snapshot();
  const auto hit=hit_test(objects,snap,selected_object,v,sx,sy,pw,ph);
  press_sx_=sx;press_sy_=sy;
  const double wx=v.world_x(sx),wy=v.world_y(sy);
  if(hit.part==Part::None){selected_object=0;selected_point=0;return hit;}
  if(hit.part==Part::StartPoint){
   for(const auto& s:snap)if(s.id==hit.id){
    middle_x_=s.x+pw/2;middle_y_=s.y+ph/2;
    grab_x_=middle_x_-wx;grab_y_=middle_y_-wy;
   }
   selected_object=0;selected_point=hit.id;held_=hit;
   return hit;
  }
  const auto* o=objects.find(hit.id);
  if(!o)return {};
  selected_point=0;selected_object=hit.id;held_=hit;
  grab_x_=wx;grab_y_=wy;
  const auto& b=o->visual.bounds;
  from_=to_={b.x,b.y,b.width,b.height};
  if(hit.part==Part::LiftEnd){const auto e=stage_edit::lift_end_box(*o);from_=to_={e.x,e.y,e.width,e.height};}
  if(hit.part==Part::DoorKey){key_x_=wx;key_y_=wy;}
  return hit;
 }

 // The mouse moved with the button down. True when the view should repaint.
 bool move(const View& v,double sx,double sy){
  if(!active())return false;
  if(!std::isfinite(sx)||!std::isfinite(sy))return false;
  if(!dragging_&&std::abs(sx-press_sx_)+std::abs(sy-press_sy_)<drag_distance)return false;
  dragging_=true;
  const double wx=v.world_x(sx),wy=v.world_y(sy);
  switch(held_.part){
   case Part::StartPoint:middle_x_=wx+grab_x_;middle_y_=wy+grab_y_;break;
   case Part::DoorKey:key_x_=wx;key_y_=wy;break;
   case Part::Corner:{
    // Whole stage units, so a dropped object lines up with typed numbers.
    const double dw=std::round(wx-grab_x_),dh=std::round(wy-grab_y_);
    to_={from_.x,from_.y,(std::max)(stage_edit::min_object_size,std::round(from_.width+dw)),
                         (std::max)(stage_edit::min_object_size,std::round(from_.height+dh))};
    break;
   }
   case Part::Body:case Part::LiftEnd:
    to_={from_.x+std::round(wx-grab_x_),from_.y+std::round(wy-grab_y_),from_.width,from_.height};break;
   default:break;
  }
  return true;
 }

 // Whether letting go now would be taken: green or red in the view.
 bool fits(const stage::InteractiveStage& objects,const stage::StageCheckpointSystem& points)const{
  if(!dragging_)return true;
  switch(held_.part){
   case Part::StartPoint:{stage_edit::StartPlace p;return stage_edit::stand_start_point(objects,middle_x_,middle_y_,p,pw_,ph_);}
   case Part::DoorKey:return stage_edit::pickup_at(objects,key_x_,key_y_)!=0;
   case Part::LiftEnd:{auto trial=objects;return stage_edit::place_lift_end(trial,held_.id,to_.x,to_.y)==stage_edit::PlaceRefusal::None;}
   case Part::Body:case Part::Corner:{
    auto trial=objects;
    return stage_edit::place_object(trial,points,held_.id,to_.x,to_.y,to_.width,to_.height,pw_,ph_)==stage_edit::PlaceRefusal::None;
   }
   default:return false;
  }
 }

 // The button came up: apply the drop to the stage, or leave it untouched
 // when refused. A press without a drag, or a drop back where it was, is
 // Nothing (no undo step). A door key let go over no pickup keeps its key.
 Drop release(stage::InteractiveStage& objects,stage::StageCheckpointSystem& points){
  Drop d;d.part=held_.part;d.id=held_.id;
  const bool moved=dragging_;
  const auto part=held_.part;const auto id=held_.id;
  cancel();
  if(!moved||part==Part::None)return d;
  auto refused=[&](stage_edit::PlaceRefusal why){d.outcome=Outcome::Refused;d.why=why;return d;};
  switch(part){
   case Part::StartPoint:{
    stage_edit::StartPlace p;
    if(!stage_edit::stand_start_point(objects,middle_x_,middle_y_,p,pw_,ph_)){d.outcome=Outcome::Refused;d.no_ground=true;return d;}
    for(const auto& s:points.snapshot())if(s.id==id&&s.x==p.x&&s.y==p.y)return d;
    if(!stage_edit::move_checkpoint(points,id,p.x,p.y))return refused(stage_edit::PlaceRefusal::NoObject);
    d.outcome=Outcome::Changed;return d;
   }
   case Part::DoorKey:{
    const auto pickup=stage_edit::pickup_at(objects,key_x_,key_y_);
    if(!pickup)return d;
    const auto* door=objects.find(id);
    if(door&&door->locked&&door->required_key==pickup)return d;
    const auto why=stage_edit::set_door_key(objects,points,id,pickup,pw_,ph_);
    if(why!=stage_edit::PlaceRefusal::None)return refused(why);
    d.outcome=Outcome::Changed;return d;
   }
   case Part::LiftEnd:{
    if(to_.x==from_.x&&to_.y==from_.y)return d;
    const auto why=stage_edit::place_lift_end(objects,id,to_.x,to_.y);
    if(why!=stage_edit::PlaceRefusal::None)return refused(why);
    d.outcome=Outcome::Changed;return d;
   }
   case Part::Body:case Part::Corner:{
    if(to_.x==from_.x&&to_.y==from_.y&&to_.width==from_.width&&to_.height==from_.height)return d;
    const auto why=stage_edit::place_object(objects,points,id,to_.x,to_.y,to_.width,to_.height,pw_,ph_);
    if(why!=stage_edit::PlaceRefusal::None)return refused(why);
    d.outcome=Outcome::Changed;return d;
   }
   default:return d;
  }
 }
};
}
