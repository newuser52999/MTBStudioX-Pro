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
 // body truly inside solid may move away from the middle of the solid it is
 // in, never deeper, so it can walk out instead of being stuck. Touching or
 // overlapping solids in its path count as one (a wall built from tiles), and
 // a body exactly at that middle may leave either way. Before, a body centred
 // in a block, or on the seam of a tiled wall, was refused every direction.
 constexpr double contact_slack=1e-7;
 const auto sweep=[&](double x,double y,double delta,bool horizontal){
  const double pos=horizontal?x:y, extent=horizontal?width:height;
  const double cross=horizontal?y:x,cross_extent=horizontal?height:width;
  double target=pos+delta;
  const auto axis=[&](const mtb::scene2d::Bounds& b,double& start,double& end){
   if(b.width<=0||b.height<=0)return false;
   start=horizontal?b.x:b.y;end=start+(horizontal?b.width:b.height);
   const double cross_start=horizontal?b.y:b.x,cross_end=cross_start+(horizontal?b.height:b.width);
   return !(cross>=cross_end-contact_slack||cross+cross_extent<=cross_start+contact_slack);
  };
  // The span of solids the body is embedded in, grown through every solid in
  // its band that touches or overlaps the span: one wall, however it is tiled.
  bool embedded=false;double span_start=0,span_end=0;
  for(const auto& b:solids){double s,e;
   if(axis(b,s,e)&&pos<e-contact_slack&&pos+extent>s+contact_slack){
    span_start=embedded?(std::min)(span_start,s):s;span_end=embedded?(std::max)(span_end,e):e;embedded=true;}}
  for(bool grew=embedded;grew;){grew=false;
   for(const auto& b:solids){double s,e;
    if(!axis(b,s,e)||s>span_end+contact_slack||e<span_start-contact_slack)continue;
    if(s<span_start){span_start=s;grew=true;}
    if(e>span_end){span_end=e;grew=true;}}}
  if(embedded){
   // Inside: move away from the wall's middle (either way from exactly on
   // it), never deeper. The wall's own tiles are not faces to stop at.
   const double middle=pos+extent/2,wall_middle=span_start+(span_end-span_start)/2;
   if((delta>0&&middle<wall_middle)||(delta<0&&middle>wall_middle))return pos;
  }
  for(const auto& b:solids){
   double start,end;
   if(!axis(b,start,end))continue;
   if(embedded&&start>=span_start-contact_slack&&end<=span_end+contact_slack)continue;
   // Every solid the body overlaps is in the span, so these lie ahead.
   if(delta>0&&pos+extent<=start+contact_slack){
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
