#pragma once
#include "survival_controls.hpp"
#include <array>
#include <cstdint>
namespace mtb::input {
struct GamepadState { double lx=0,ly=0,rx=0,ry=0,lt=0,rt=0; std::uint32_t buttons=0; bool connected=false; };
struct GamepadProfile { std::uint32_t walk=0x2000,attack=0x1000; double trigger_threshold=0.5; bool invert_y=false; };
inline bool map_gamepad(const GamepadState& s,const GamepadProfile& p,mtb::survival::ControlInput& out){
 if(!s.connected){out={};return false;}
 if(!std::isfinite(s.lx)||!std::isfinite(s.ly)||!std::isfinite(s.rx)||!std::isfinite(s.ry)||!std::isfinite(s.lt)||!std::isfinite(s.rt)||!std::isfinite(p.trigger_threshold)||p.trigger_threshold<=0||p.trigger_threshold>1){out={};return false;}
 auto axis=[](double v){return std::clamp(v,-1.0,1.0);};
 out={axis(s.lx),axis(s.ly),axis(s.rx),axis(s.ry)*(p.invert_y?-1:1),(s.buttons&p.walk)!=0,s.lt>=p.trigger_threshold,s.rt>=p.trigger_threshold,(s.buttons&p.attack)!=0};return true;
}
}
