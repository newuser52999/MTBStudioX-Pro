#pragma once
#include "survival_character_motion.hpp"
#include "scene2d.hpp"
#include <algorithm>
#include <cmath>
#include <vector>
namespace mtb::survival {
// Temporary scene collision adapter; independent of MTBX provider selection.
inline bool advance_with_collision(const ControlPolicy& policy,const CameraPolicy& camera,const ControlInput& input,double seconds,CharacterPose& pose,double width,double height,const std::vector<mtb::scene2d::Bounds>& solids){
 if(!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)return false;
 for(const auto& b:solids)if(!b.valid())return false;
 if(!mtb::scene2d::Bounds{pose.x,pose.y,width,height}.valid())return false;
 auto next=pose;if(!advance_character(policy,camera,input,seconds,next))return false;
 if(!mtb::scene2d::Bounds{next.x,next.y,width,height}.valid())return false;
 // Sweep each axis independently, preserving wall sliding.
 const auto sweep=[&](double x,double y,double delta,bool horizontal){
  double allowed=delta;
  for(const auto& b:solids){
   if(b.width<=0||b.height<=0)continue;
   const double pos=horizontal?x:y, extent=horizontal?width:height;
   const double cross=horizontal?y:x,cross_extent=horizontal?height:width;
   const double start=horizontal?b.x:b.y,end=start+(horizontal?b.width:b.height);
   const double cross_start=horizontal?b.y:b.x,cross_end=cross_start+(horizontal?b.height:b.width);
   if(cross>=cross_end||cross+cross_extent<=cross_start)continue;
   if(delta>0&&pos+extent<=start)allowed=(std::min)(allowed,start-pos-extent);
   else if(delta<0&&pos>=end)allowed=(std::max)(allowed,end-pos);
   else if(pos<end&&pos+extent>start)allowed=0;
  }
  return allowed;
 };
 next.x=pose.x+sweep(pose.x,pose.y,next.x-pose.x,true);
 next.y=pose.y+sweep(next.x,pose.y,next.y-pose.y,false);
 if(!mtb::scene2d::Bounds{next.x,next.y,width,height}.valid())return false;
 pose=next;return true;
}
}
