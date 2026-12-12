#pragma once
#include "gamepad_mapping.hpp"
#include "fighting_input_router.hpp"
namespace mtb::fighting {
inline std::uint64_t fighting_buttons(const mtb::input::GamepadState& s){
 if(!s.connected)return 0;
 std::uint64_t mask=s.buttons;
 if(std::isfinite(s.lx)){if(s.lx>0.5)mask|=8;if(s.lx< -0.5)mask|=4;}
 if(std::isfinite(s.ly)){if(s.ly>0.5)mask|=1;if(s.ly< -0.5)mask|=2;}
 if(std::isfinite(s.lt)&&s.lt>0.5)mask|=1ull<<32;
 if(std::isfinite(s.rt)&&s.rt>0.5)mask|=1ull<<33;
 return mask;
}
inline bool record_gamepad(FighterInputRouter& router,const TeamElimination& round,unsigned team,std::uint64_t frame,const mtb::input::GamepadState& state){
 return router.record(round,team,frame,fighting_buttons(state));
}
}
