#pragma once
// MTBStudioX Pro original survival-horror control-policy layer.
// Engine-side input translation only; no hooks or game-specific content.
#include <algorithm>
#include <cmath>
namespace mtb::survival {
enum class ControlStyle { ClassicTank, Modern };
struct ControlInput {
 double move_x=0,move_y=0; // right/up-positive local stick or keyboard axes
 double look_x=0,look_y=0;
 bool walk=false;
 bool aim=false;
 bool fire=false;
 bool attack=false;
};
struct ControlOutput {
 double move_x=0,move_y=0; // horizontal world-space displacement direction
 double turn=0; // signed heading-rate input (classic tank mode)
 double look_x=0,look_y=0;
 double speed=0;
 bool aim=false;
 bool shoot=false;
 bool attack=false;
};
class ControlPolicy {
 ControlStyle style_=ControlStyle::ClassicTank;
 double deadzone_=0.15, walk_speed_=1.5, run_speed_=3.5;
 static bool finite(const ControlInput& input){
  return std::isfinite(input.move_x)&&std::isfinite(input.move_y)&&
   std::isfinite(input.look_x)&&std::isfinite(input.look_y);
 }
 static void normalize(double& x,double& y){
  const double magnitude=std::hypot(x,y);
  if(magnitude>1.0){x/=magnitude;y/=magnitude;}
 }
 // One axis through the dead zone, rescaled so the edge of the zone is 0
 // and full travel is still 1.
 double axial(double v)const{
  const double a=std::abs(v);
  if(a<=deadzone_)return 0;
  const double scaled=(std::min)((a-deadzone_)/(1.0-deadzone_),1.0);
  return v<0?-scaled:scaled;
 }
public:
 ControlStyle style()const{return style_;}
 double deadzone()const{return deadzone_;}
 bool select(ControlStyle style){
  if(style!=ControlStyle::ClassicTank&&style!=ControlStyle::Modern)return false;
  style_=style;return true;
 }
 bool set_deadzone(double threshold){
  if(!std::isfinite(threshold)||threshold<0||threshold>=1)return false;
  deadzone_=threshold;return true;
 }
 bool set_speeds(double walk_speed,double run_speed){
  if(!std::isfinite(walk_speed)||!std::isfinite(run_speed)||
    walk_speed<=0||run_speed<walk_speed||run_speed>100)return false;
  walk_speed_=walk_speed;run_speed_=run_speed;return true;
 }
 bool translate(const ControlInput& input,double heading_degrees,
                double camera_yaw_degrees,ControlOutput& output)const{
  if(!finite(input)||!std::isfinite(heading_degrees)||!std::isfinite(camera_yaw_degrees))return false;
  double mx=std::clamp(input.move_x,-1.0,1.0);
  double my=std::clamp(input.move_y,-1.0,1.0);
  if(style_==ControlStyle::ClassicTank){
   // Tank axes are independent: the vertical one is the throttle and the
   // horizontal one steers. Forward plus turn (W+D, a d-pad diagonal) is a
   // full-speed walk and a full-rate turn, not 71 % of each.
   mx=axial(mx);my=axial(my);
  }else{
   normalize(mx,my);
   const double magnitude=std::hypot(mx,my);
   if(magnitude<=deadzone_){mx=0;my=0;}
   else {const double scaled=(magnitude-deadzone_)/(1.0-deadzone_);
    mx=mx/magnitude*scaled;my=my/magnitude*scaled;}
  }
  ControlOutput next{};
  next.aim=input.aim;
  next.shoot=input.aim&&input.fire;
  next.attack=input.attack&&!next.shoot;
  next.look_x=std::clamp(input.look_x,-1.0,1.0);
  next.look_y=std::clamp(input.look_y,-1.0,1.0);
  const double speed=input.walk?walk_speed_:run_speed_;
  if(style_==ControlStyle::ClassicTank){
   // Forward/back along character heading, horizontal axis turns in place.
   const double radians=std::remainder(heading_degrees,360.0)*0.017453292519943295;
   next.move_x=std::sin(radians)*my;
   next.move_y=std::cos(radians)*my;
   next.turn=mx;
   next.speed=std::abs(my)*speed;
  }else{
   // Camera-relative strafe + forward movement (screen up is +Y).
   const double radians=std::remainder(camera_yaw_degrees,360.0)*0.017453292519943295;
   next.move_x=mx*std::cos(radians)+my*std::sin(radians);
   next.move_y=my*std::cos(radians)-mx*std::sin(radians);
   next.speed=std::hypot(mx,my)*speed;
  }
  output=next;return true;
 }
};
}
