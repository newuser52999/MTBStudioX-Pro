#pragma once
#include "gamepad_mapping.hpp"
#include "sim_make_engine_registry.hpp"
#include <array>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mtb::hybrid {
struct PlayerActions {
 bool connected=false;
 double move_x=0,move_y=0,look_x=0,look_y=0;
 bool primary=false,secondary=false,jump=false,dash=false,interact=false,menu=false;
};
struct HybridInputMap {
 std::uint32_t primary=0x1000,secondary=0x2000,jump=0x1000,dash=0x2000;
 std::uint32_t interact=0x4000,menu=0x8000;
 double deadzone=0.15;
 bool valid()const {
  return std::isfinite(deadzone)&&deadzone>=0&&deadzone<1&&primary&&secondary&&jump&&dash&&interact&&menu;
 }
};
class HybridInputRouter {
 HybridInputMap map_{};
 static double axis(double value,double deadzone) {
  if(!std::isfinite(value))return 0;
  value=std::clamp(value,-1.0,1.0);
  return std::abs(value)<=deadzone?0.0:value;
 }
public:
 const HybridInputMap& mapping()const{return map_;}
 bool configure(const HybridInputMap& map){if(!map.valid())return false;map_=map;return true;}
 bool route(sim_make::EngineId engine,unsigned local_players,
            const std::array<mtb::input::GamepadState,4>& states,
            std::array<PlayerActions,4>& output)const {
  unsigned limit=0;
  switch(engine){
   case sim_make::EngineId::Fighting:limit=4;break;
   case sim_make::EngineId::Platformer:
   case sim_make::EngineId::SurvivalHorror:
   case sim_make::EngineId::TransportTycoon:
   case sim_make::EngineId::Fps:limit=1;break;
   default:return false;
  }
  if(local_players==0||local_players>limit)return false;
  std::array<PlayerActions,4> next{};
  for(unsigned i=0;i<local_players;++i){
   const auto& s=states[i];
   if(!s.connected)continue;
   if(!std::isfinite(s.lx)||!std::isfinite(s.ly)||!std::isfinite(s.rx)||!std::isfinite(s.ry)||!std::isfinite(s.lt)||!std::isfinite(s.rt))return false;
   auto& a=next[i];a.connected=true;
   a.move_x=axis(s.lx,map_.deadzone);
   a.move_y=axis(s.ly,map_.deadzone);
   a.look_x=axis(s.rx,map_.deadzone);
   a.look_y=axis(s.ry,map_.deadzone);
   a.primary=(s.buttons&map_.primary)!=0;
   a.secondary=(s.buttons&map_.secondary)!=0;
   a.jump=(s.buttons&map_.jump)!=0;
   a.dash=(s.buttons&map_.dash)!=0;
   a.interact=(s.buttons&map_.interact)!=0;
   a.menu=(s.buttons&map_.menu)!=0;
   if(s.lt>=0.5)a.secondary=true;
   if(s.rt>=0.5)a.primary=true;
  }
  output=next;return true;
 }
};
} // namespace mtb::hybrid
