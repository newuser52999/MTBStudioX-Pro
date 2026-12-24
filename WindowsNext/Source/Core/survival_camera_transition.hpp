#pragma once
// Original, self-contained survival horror camera transitions.
// No proprietary game content, game hooks, injection or external runtime.
#include "frame_countdown.hpp"
#include <algorithm>
#include <cmath>
namespace mtb::survival {
struct CameraPose {
 double x=0,y=0,z=0;
 double yaw=0,pitch=0,fov=70;
};
inline bool valid_camera_pose(const CameraPose& p){
 return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z)&&
        std::isfinite(p.yaw)&&std::isfinite(p.pitch)&&std::isfinite(p.fov)&&
        p.fov>=30&&p.fov<=120;
}
class CameraTransition {
 CameraPose from_{},to_{};
 double duration_=0,elapsed_=0;
 bool playing_=false;
public:
 bool start(const CameraPose& from,const CameraPose& to,double seconds){
  if(!valid_camera_pose(from)||!valid_camera_pose(to)||!std::isfinite(seconds)||seconds<0)return false;
  from_=from;to_=to;duration_=seconds;elapsed_=0;playing_=seconds>0;
  return true;
 }
 bool playing()const{return playing_;}
 double progress()const{return duration_<=0?1.0:std::clamp(elapsed_/duration_,0.0,1.0);}
 CameraPose pose()const{
  const double t=progress(),s=t*t*(3-2*t);
  const auto lerp=[s](double a,double b){return a*(1-s)+b*s;};
  // Shortest-arc yaw avoids a full spin around the -180/180 seam.
  const double yaw=std::remainder(from_.yaw,360.0);
  const double delta=std::remainder(std::remainder(to_.yaw,360.0)-yaw,360.0);
  return {lerp(from_.x,to_.x),lerp(from_.y,to_.y),lerp(from_.z,to_.z),
   yaw+delta*s,lerp(from_.pitch,to_.pitch),lerp(from_.fov,to_.fov)};
 }
 bool advance(double seconds){
  if(!std::isfinite(seconds)||seconds<0)return false;
  if(!playing_)return true;
  // Ends on the frame that reaches its length, give or take a microsecond of
  // rounding residue (before, many lengths and frame rates ran one frame over).
  const double elapsed=elapsed_+seconds;
  if(mtb::gameplay::reached(elapsed,duration_)){elapsed_=duration_;playing_=false;}
  else elapsed_=elapsed;
  return true;
 }
 void finish(){elapsed_=duration_;playing_=false;}
};
}
