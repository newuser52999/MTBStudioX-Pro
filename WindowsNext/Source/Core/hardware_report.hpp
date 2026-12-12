#pragma once
#include "hardware_bridge.hpp"
#include "hardware_calibration.hpp"
#include <vector>
namespace mtb::input {
// Explicit custom firmware format, not a generic HID descriptor parser.
// Four little-endian 16-bit axes, two 8-bit triggers, 32-bit buttons.
inline bool decode_custom_report(const std::vector<std::uint8_t>& bytes,const std::array<AxisCalibration,4>& calibration,GamepadState& out){
 if(bytes.size()!=14)return false;
 std::array<double,4> axes{};
 for(unsigned i=0;i<4;++i){
  unsigned raw=unsigned(bytes[2*i])|(unsigned(bytes[2*i+1])<<8);
  if(!calibration[i].apply(raw,axes[i]))return false;
 }
 std::uint32_t buttons=0;
 for(unsigned i=0;i<4;++i)buttons|=std::uint32_t(bytes[10+i])<<(8*i);
 out={axes[0],axes[1],axes[2],axes[3],double(bytes[8])/255.0,double(bytes[9])/255.0,buttons,true};
 return true;
}
inline bool submit_custom_report(HardwareBridge& bridge,HardwareTransport transport,std::uint64_t id,const std::vector<std::uint8_t>& bytes,const std::array<AxisCalibration,4>& calibration){
 GamepadState state;
 return decode_custom_report(bytes,calibration,state)&&bridge.submit({transport,id,state});
}
}
