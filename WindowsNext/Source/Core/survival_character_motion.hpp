#pragma once
#include "survival_controls.hpp"
#include "survival_camera.hpp"
#include <algorithm>
#include <cmath>
namespace mtb::survival {
struct CharacterPose { double x=0,y=0,heading=0,camera_yaw=0,camera_pitch=0; };
inline bool advance_character(const ControlPolicy& policy,const CameraPolicy& camera,const ControlInput& input,double seconds,CharacterPose& pose){
 if(!std::isfinite(seconds)||seconds<0||seconds>0.25||!std::isfinite(pose.x)||!std::isfinite(pose.y)||!std::isfinite(pose.camera_pitch))return false;
 ControlOutput out;
 if(!policy.translate(input,pose.heading,pose.camera_yaw,out))return false;
 auto next=pose;
 const double dt=seconds*camera.time_scale();
 const double magnitude=std::hypot(out.move_x,out.move_y);
 if(magnitude>0){next.x+=out.move_x/magnitude*out.speed*dt;next.y+=out.move_y/magnitude*out.speed*dt;}
 if(policy.style()==ControlStyle::ClassicTank)next.heading=std::remainder(pose.heading+out.turn*180*dt,360.0);
 else if(magnitude>0)next.heading=std::atan2(out.move_x,out.move_y)*57.29577951308232;
 if(camera.mode()==CameraMode::Follow||camera.mode()==CameraMode::FirstPerson){
 next.camera_yaw=std::remainder(pose.camera_yaw+out.look_x*120*dt,360.0);
 next.camera_pitch=std::clamp(pose.camera_pitch+out.look_y*90*dt,-85.0,85.0);}
 if(!std::isfinite(next.x)||!std::isfinite(next.y)||!std::isfinite(next.heading)||!std::isfinite(next.camera_yaw)||!std::isfinite(next.camera_pitch))return false;
 pose=next;return true;
}
}
