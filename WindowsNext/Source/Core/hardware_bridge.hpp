#pragma once
#include "gamepad_mapping.hpp"
namespace mtb::input {
enum class HardwareTransport { USB_HID, Bluetooth, Serial };
struct HardwareSample {
 HardwareTransport transport=HardwareTransport::USB_HID;
 std::uint64_t device_id=0;
 GamepadState state{};
};
class HardwareBridge {
 std::array<std::uint64_t,4> ids_{};
 std::array<GamepadState,4> states_{};
 bool enabled_=false;
public:
 void enable(bool value){enabled_=value;if(!value){ids_={};states_={};}}
 bool enabled()const{return enabled_;}
 bool assign(unsigned player,std::uint64_t id){
  if(!enabled_||player>=4||id==0)return false;
  for(unsigned i=0;i<4;++i)if(i!=player&&ids_[i]==id)return false;
  ids_[player]=id;states_[player]={};return true;
 }
 bool submit(const HardwareSample& sample){
  if(!enabled_||sample.device_id==0||static_cast<unsigned>(sample.transport)>2)return false;
  for(unsigned i=0;i<4;++i)if(ids_[i]==sample.device_id){
   mtb::survival::ControlInput out;
   if(!map_gamepad(sample.state,GamepadProfile{},out)){states_[i]={};return !sample.state.connected;}
   states_[i]=sample.state;return true;
  }
  return false;
 }
 GamepadState read(unsigned player)const{return enabled_&&player<4?states_[player]:GamepadState{};}
};
}
