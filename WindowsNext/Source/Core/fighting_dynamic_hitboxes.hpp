#pragma once
#include "fighting_movement.hpp"
#include "fighting_hitboxes.hpp"
namespace mtb::fighting {
inline bool build_fighter_hitboxes(const std::array<mtb::scene2d::Bounds,2>& p,double reach,HitboxWorld& out){
 if(!std::isfinite(reach)||reach<=0)return false;
 HitboxWorld next;
 for(unsigned i=0;i<2;++i){
 const auto& b=p[i];if(!b.valid()||b.width<=0||b.height<=0)return false;
 bool right=p[1-i].x+p[1-i].width/2>=b.x+b.width/2;
 mtb::scene2d::Bounds attack{right?b.x+b.width:b.x-reach,b.y,reach,b.height};
 if(!next.add({2*i+1,attack,0,true,true},i+1,HitboxRole::Attack)||!next.add({2*i+2,b,0,true,true},i+1,HitboxRole::Hurt))return false;
 }
 out=std::move(next);return true;
}
}
