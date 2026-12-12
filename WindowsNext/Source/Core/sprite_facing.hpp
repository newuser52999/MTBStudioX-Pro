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
inline bool atlas_supports_facing(const Atlas& atlas,unsigned facing){return atlas.valid()&&facing<atlas.facings;}
}
