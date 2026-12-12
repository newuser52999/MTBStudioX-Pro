#pragma once
#include "input_providers.hpp"
#include "hardware_calibration.hpp"
#include <array>
#include <istream>
#include <ostream>
#include <iomanip>
#include <limits>
namespace mtb::input {
struct ControllerProfile {
 InputProvider provider=InputProvider::Automatic;
 std::array<AxisCalibration,4> axes{};
 GamepadProfile mapping{};
 bool valid()const{
  if(static_cast<unsigned>(provider)>4||!std::isfinite(mapping.trigger_threshold)||mapping.trigger_threshold<0||mapping.trigger_threshold>1)return false;
  for(const auto& a:axes)if(!a.valid())return false;
  return true;
 }
};
using ControllerProfiles=std::array<ControllerProfile,4>;
inline bool save_profiles(std::ostream& out,const ControllerProfiles& profiles){
 for(const auto& p:profiles)if(!p.valid())return false;
 out<<"MTB_CONTROLLER_1\n"<<std::setprecision(std::numeric_limits<double>::max_digits10);
 for(const auto& p:profiles){
 out<<static_cast<unsigned>(p.provider)<<' '<<p.mapping.walk<<' '<<p.mapping.attack<<' '<<p.mapping.trigger_threshold<<' '<<int(p.mapping.invert_y)<<'\n';
 for(const auto& a:p.axes)out<<a.minimum<<' '<<a.center<<' '<<a.maximum<<' '<<a.deadzone<<' '<<int(a.inverted)<<'\n';
 }return bool(out);
}
inline bool load_profiles(std::istream& in,ControllerProfiles& profiles){
 std::string magic;if(!(in>>magic)||magic!="MTB_CONTROLLER_1")return false;
 ControllerProfiles next{};
 for(auto& p:next){
 unsigned provider=0;int invert=0;
 if(!(in>>provider>>p.mapping.walk>>p.mapping.attack>>p.mapping.trigger_threshold>>invert)||provider>4||(invert!=0&&invert!=1))return false;
 p.provider=static_cast<InputProvider>(provider);p.mapping.invert_y=invert!=0;
 for(auto& a:p.axes){if(!(in>>a.minimum>>a.center>>a.maximum>>a.deadzone>>invert)||(invert!=0&&invert!=1))return false;a.inverted=invert!=0;}
 if(!p.valid())return false;
 }in>>std::ws;if(!in.eof())return false;profiles=next;return true;
}
}
