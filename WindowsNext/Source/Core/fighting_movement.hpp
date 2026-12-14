#pragma once
#include "fighting_scene.hpp"
#include "gamepad_mapping.hpp"
#include <algorithm>
#include <cmath>
namespace mtb::fighting {
// Left-stick reading for one fighter: a disconnected pad, or a NaN or infinite
// stick, counts as centred, so one bad reading never freezes the other fighter.
inline double fighter_walk_axis(const mtb::input::GamepadState& pad){
 if(!pad.connected||!std::isfinite(pad.lx))return 0;
 const double axis=std::clamp(pad.lx,-1.0,1.0);
 return std::abs(axis)<0.15?0:axis;
}
// Walks both fighters along the arena floor for one step.
// Each fighter moves on its own: a fighter walking into the other stops at
// contact while the other still walks away or holds still. Fighters never pass
// each other. Returns false only for invalid arguments, leaving p unchanged.
inline bool move_fighters(std::array<mtb::scene2d::Bounds,2>& p,const std::array<mtb::input::GamepadState,2>& input,double stage_width,double speed,double dt){
 if(!std::isfinite(stage_width)||!std::isfinite(speed)||!std::isfinite(dt)||stage_width<=0||speed<0||dt<0||dt>0.25)return false;
 std::array<double,2> cur{},want{};
 for(unsigned i=0;i<2;++i){
  if(!p[i].valid()||p[i].width<=0||p[i].width>stage_width)return false;
  cur[i]=std::clamp(p[i].x,0.0,stage_width-p[i].width);
  want[i]=std::clamp(cur[i]+fighter_walk_axis(input[i])*speed*dt,0.0,stage_width-p[i].width);
 }
 const unsigned l=cur[0]<cur[1]?0:1,r=1-l;
 const bool stacked=p[l].y<p[r].y+p[r].height&&p[r].y<p[l].y+p[l].height&&p[l].height>0&&p[r].height>0;
 const double need=stacked?p[l].width:0; // gap from the left fighter's x to the right fighter's x
 // Overlap is tested as x+width>other.x, the same sum Bounds::intersects uses:
 // a difference of exactly `need` can still overlap by one rounding step.
 // With need=0 (one fighter in the air) it stops them passing each other.
 auto overlaps=[need](double left,double right){return left+need>right;};
 double nl=want[l],nr=want[r];
 if(overlaps(cur[l],cur[r])){
  // Already overlapping (an old position): only moves apart are allowed.
  nl=std::min(nl,cur[l]);nr=std::max(nr,cur[r]);
 }else if(overlaps(nl,nr)){
  // Both moves together close too far: shrink the inward parts until they touch.
  const double in_l=std::max(0.0,nl-cur[l]),in_r=std::max(0.0,cur[r]-nr);
  const double deficit=need-(nr-nl),inward=in_l+in_r;
  const double keep=inward>0?std::clamp((inward-deficit)/inward,0.0,1.0):0;
  if(in_l>0)nl=cur[l]+in_l*keep;
  if(in_r>0)nr=cur[r]-in_r*keep;
  if(overlaps(nl,nr)){ // rounding: put the inward movers back where they were
   if(in_l>0)nl=cur[l];
   if(in_r>0)nr=cur[r];
  }
 }
 p[l].x=nl;p[r].x=nr;
 return true;
}
}
