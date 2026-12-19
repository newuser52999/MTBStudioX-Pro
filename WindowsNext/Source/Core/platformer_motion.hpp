#pragma once
// MTBStudioX Pro: original, engine-independent 2D platformer movement state.
// References are design inputs only; no Unity or Godot code is incorporated.
#include "frame_countdown.hpp"
#include <algorithm>
#include <cmath>
namespace mtb::platformer {
struct Tuning {
 double run_speed=7.0, acceleration=65.0, gravity=28.0, jump_speed=11.0;
 double max_fall_speed=22.0, coyote_seconds=0.10, jump_buffer_seconds=0.12;
 double dash_speed=17.0, dash_seconds=0.13;
};
struct Input {double move=0;bool jump_pressed=false;bool dash_pressed=false;};
struct Motion {
 double x=0,y=0,vx=0,vy=0,coyote_left=0,jump_buffer_left=0,dash_left=0;
 bool grounded=false,can_dash=true,has_double_jump=false,double_jump_available=false;
};
inline bool valid_tuning(const Tuning& t) noexcept {
 return std::isfinite(t.run_speed)&&t.run_speed>=0&&
        std::isfinite(t.acceleration)&&t.acceleration>0&&
        std::isfinite(t.gravity)&&t.gravity>=0&&
        std::isfinite(t.jump_speed)&&t.jump_speed>=0&&
        std::isfinite(t.max_fall_speed)&&t.max_fall_speed>=0&&
        std::isfinite(t.coyote_seconds)&&t.coyote_seconds>=0&&t.coyote_seconds<=10&&
        std::isfinite(t.jump_buffer_seconds)&&t.jump_buffer_seconds>=0&&t.jump_buffer_seconds<=10&&
        std::isfinite(t.dash_speed)&&t.dash_speed>=0&&
        std::isfinite(t.dash_seconds)&&t.dash_seconds>=0&&t.dash_seconds<=10;
}
inline bool valid_motion(const Motion& s) noexcept {
 return std::isfinite(s.x)&&std::isfinite(s.y)&&
        std::isfinite(s.vx)&&std::isfinite(s.vy)&&
        std::isfinite(s.coyote_left)&&s.coyote_left>=0&&
        std::isfinite(s.jump_buffer_left)&&s.jump_buffer_left>=0&&
        std::isfinite(s.dash_left)&&s.dash_left>=0;
}
inline void step(Motion& s,const Tuning& t,Input in,double dt){
 // Reject malformed configuration/state before mutating the simulation.
 if(!std::isfinite(dt)||dt<=0||dt>0.1||!valid_tuning(t)||!valid_motion(s))return;
 if(s.grounded){s.coyote_left=t.coyote_seconds;s.double_jump_available=s.has_double_jump;s.can_dash=true;}
 else s.coyote_left=mtb::gameplay::count_down(s.coyote_left,dt);
 s.jump_buffer_left=in.jump_pressed?t.jump_buffer_seconds:mtb::gameplay::count_down(s.jump_buffer_left,dt);
 const double dir=std::isfinite(in.move)?std::clamp(in.move,-1.0,1.0):0.0;
 if(in.dash_pressed&&s.can_dash&&s.dash_left<=0&&dir!=0){
  s.can_dash=false;s.dash_left=t.dash_seconds;s.vx=dir*t.dash_speed;s.vy=0;
 }
 if(s.dash_left>0){
  s.dash_left=mtb::gameplay::count_down(s.dash_left,dt);
 }else{
  const double target=dir*t.run_speed;
  s.vx+=std::clamp(target-s.vx,-t.acceleration*dt,t.acceleration*dt);
  if(s.jump_buffer_left>0&&(s.grounded||s.coyote_left>0||s.double_jump_available)){
   const bool air_jump=!s.grounded&&s.coyote_left<=0;
   if(air_jump)s.double_jump_available=false;
   s.vy=-t.jump_speed;s.grounded=false;s.coyote_left=0;s.jump_buffer_left=0;
  }
  s.vy=std::min(t.max_fall_speed,s.vy+t.gravity*dt);
 }
 s.x+=s.vx*dt;s.y+=s.vy*dt;
}
}
