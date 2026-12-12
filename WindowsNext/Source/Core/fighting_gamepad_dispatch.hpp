#pragma once
#include "fighting_gamepad.hpp"
#include "fighting_command_dispatch.hpp"
namespace mtb::fighting {
class GamepadDispatch {
 std::array<CommandDispatch,4> dispatch_{};
public:
 bool add(unsigned player,CommandAction action){return player<4&&dispatch_[player].add(std::move(action));}
 bool tick(unsigned player,std::uint64_t frame,const mtb::input::GamepadState& state,std::uint64_t& action){
 action=0;if(player>=4)return false;
 if(!state.connected){dispatch_[player].clear();return true;}
 return dispatch_[player].tick(frame,fighting_buttons(state),action);
 }
 void reset_player(unsigned player){if(player<4)dispatch_[player].clear();}
 void reset(){for(auto& d:dispatch_)d.clear();}
};
}
