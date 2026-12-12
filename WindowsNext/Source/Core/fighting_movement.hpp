#pragma once
#include "fighting_scene.hpp"
#include "gamepad_mapping.hpp"
namespace mtb::fighting {
inline bool move_fighters(std::array<mtb::scene2d::Bounds,2>& p,const std::array<mtb::input::GamepadState,2>& input,double stage_width,double speed,double dt){
 if(!std::isfinite(stage_width)||!std::isfinite(speed)||!std::isfinite(dt)||stage_width<=0||speed<0||dt<0||dt>0.25)return false;
 auto next=p;
 for(unsigned i=0;i<2;++i){
 if(!p[i].valid()||p[i].width<=0||p[i].width>stage_width||!std::isfinite(input[i].lx))return false;
 double axis=input[i].connected?std::clamp(input[i].lx,-1.0,1.0):0;
 if(std::abs(axis)<0.15)axis=0;
 next[i].x=std::clamp(p[i].x+axis*speed*dt,0.0,stage_width-p[i].width);
 }
 if(next[0].intersects(next[1]))return false;
 if((p[0].x<p[1].x)!=(next[0].x<next[1].x))return false;
 p=next;return true;
}
}
