#pragma once
#include "sprite_atlas.hpp"
#include <cmath>
namespace mtb::sprites {
// Direction convention: 0=east, then clockwise. Four/eight-way atlases supported.
inline bool facing_from_direction(double dx,double dy,unsigned facings,unsigned& out){
 if(!std::isfinite(dx)||!std::isfinite(dy)||(facings!=1&&facings!=4&&facings!=8))return false;
 if(facings==1){out=0;return true;}
 if(dx==0&&dy==0)return false;
 constexpr double tau=6.28318530717958647692;
 double angle=std::atan2(dy,dx);if(angle<0)angle+=tau;
 const auto sector=static_cast<unsigned>(std::floor(angle/tau*facings+0.5))%facings;
 out=sector;return true;
}
// Which way a sprite on a side-on stage faces to look toward `target_x`: east
// (0) or west (half way round, facings/2). Works for any facing count, not
// only 1/4/8, so a two-way left/right atlas turns too. When the two are level
// or a position is not a number the sprite keeps `current`, so two fighters
// standing on the same spot do not both snap to west.
inline unsigned face_toward(double own_x,double target_x,unsigned facings,unsigned current){
 if(facings<=1)return 0;
 const unsigned kept=current<facings?current:0;
 if(!std::isfinite(own_x)||!std::isfinite(target_x)||own_x==target_x)return kept;
 unsigned out=kept;
 if(facings==4||facings==8){if(facing_from_direction(target_x-own_x,0,facings,out))return out;return kept;}
 return target_x>own_x?0:facings/2;
}
inline bool atlas_supports_facing(const Atlas& atlas,unsigned facing){return atlas.valid()&&facing<atlas.facings;}
}
