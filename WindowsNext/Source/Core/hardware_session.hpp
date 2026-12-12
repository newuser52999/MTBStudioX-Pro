#pragma once
#include "hardware_report.hpp"
namespace mtb::input {
class HardwareSession {
 std::uint64_t id_=0,last_=0,timeout_=1000;
 HardwareTransport transport_=HardwareTransport::USB_HID;
 bool live_=false;
public:
 bool configure(std::uint64_t id,HardwareTransport transport,std::uint64_t timeout){
  if(live_||!id||!timeout||timeout>60000||static_cast<unsigned>(transport)>2)return false;
  id_=id;transport_=transport;timeout_=timeout;return true;
 }
 bool connected()const{return live_;}
 bool receive(HardwareBridge& bridge,const std::vector<std::uint8_t>& bytes,const std::array<AxisCalibration,4>& calibration,std::uint64_t now){
  if(!id_||(live_&&now<last_)||!submit_custom_report(bridge,transport_,id_,bytes,calibration))return false;
  last_=now;live_=true;return true;
 }
 void disconnect(HardwareBridge& bridge){
  if(live_)bridge.submit({transport_,id_,{}});
  live_=false;
 }
 bool expire(HardwareBridge& bridge,std::uint64_t now){
  if(!live_||now<last_||now-last_<timeout_)return false;
  disconnect(bridge);return true;
 }
};
}
