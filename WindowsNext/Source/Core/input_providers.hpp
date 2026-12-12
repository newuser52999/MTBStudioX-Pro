#pragma once
#include "gamepad_mapping.hpp"
namespace mtb::input {
enum class InputProvider { Automatic, XInput, SDL, HardwareBridge, Disabled };
struct ProviderStates { GamepadState xinput{},sdl{},hardware{}; };
inline GamepadState select_input(InputProvider p,const ProviderStates& s){
 switch(p){
 case InputProvider::Automatic: if(s.xinput.connected)return s.xinput;if(s.sdl.connected)return s.sdl;return s.hardware.connected?s.hardware:GamepadState{};
 case InputProvider::XInput:return s.xinput.connected?s.xinput:GamepadState{};
 case InputProvider::SDL:return s.sdl.connected?s.sdl:GamepadState{};
 case InputProvider::HardwareBridge:return s.hardware.connected?s.hardware:GamepadState{};
 default:return {};
 }
}
class PlayerInputProviders {
 std::array<InputProvider,4> choices_{};
public:
 bool select(unsigned player,InputProvider p){if(player>=4||static_cast<unsigned>(p)>4)return false;choices_[player]=p;return true;}
 GamepadState read(unsigned player,const ProviderStates& s)const{return player<4?select_input(choices_[player],s):GamepadState{};}
};
}
