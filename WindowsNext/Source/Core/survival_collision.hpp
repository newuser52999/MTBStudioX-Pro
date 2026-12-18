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
 // Sweep each axis independently, preserving wall sliding. The sweep returns
 // the new position, not a distance: a stop against a face is placed so the
 // body ends exactly at the face (pos+extent<=face), never an ulp inside it.
 // Before, pose.x+(face-pose.x-width) could round past the face; the next
 // frame then saw an overlap and refused every move on both axes, leaving the
 // player frozen against the wall for good.
 // Contacts within contact_slack count as touching, so a body that already
 // grazes a face (old saves, another provider) can still slide along it. A
 // body truly inside a solid may move away from the solid's middle, never
 // deeper, so it can walk out instead of being stuck.
 constexpr double contact_slack=1e-7;
 const auto sweep=[&](double x,double y,double delta,bool horizontal){
  const double pos=horizontal?x:y, extent=horizontal?width:height;
  const double cross=horizontal?y:x,cross_extent=horizontal?height:width;
  double target=pos+delta;
  for(const auto& b:solids){
   if(b.width<=0||b.height<=0)continue;
   const double start=horizontal?b.x:b.y,end=start+(horizontal?b.width:b.height);
   const double cross_start=horizontal?b.y:b.x,cross_end=cross_start+(horizontal?b.height:b.width);
   if(cross>=cross_end-contact_slack||cross+cross_extent<=cross_start+contact_slack)continue;
   if(pos<end-contact_slack&&pos+extent>start+contact_slack){
    const double middle=pos+extent/2,solid_middle=start+(end-start)/2;
    if(delta>0&&middle<=solid_middle)target=(std::min)(target,pos);
    else if(delta<0&&middle>=solid_middle)target=(std::max)(target,pos);
   }else if(delta>0&&pos+extent<=start+contact_slack){
    double stop=start-extent;
    for(int i=0;i<8&&stop+extent>start;++i)stop=std::nextafter(stop,-HUGE_VAL);
    target=(std::min)(target,(std::max)(stop,pos));
   }else if(delta<0&&pos>=end-contact_slack){
    target=(std::max)(target,(std::min)(end,pos));
   }
  }
  return target;
 };
 next.x=sweep(pose.x,pose.y,next.x-pose.x,true);
 next.y=sweep(next.x,pose.y,next.y-pose.y,false);
 if(!mtb::scene2d::Bounds{next.x,next.y,width,height}.valid())return false;
 pose=next;return true;
}
}
