#pragma once
#include <algorithm>
#include <cmath>
namespace mtb::input {
struct AxisCalibration {
 double minimum=-1,center=0,maximum=1,deadzone=0.05;
 bool inverted=false;
 bool valid()const{return std::isfinite(minimum)&&std::isfinite(center)&&std::isfinite(maximum)&&minimum<center&&center<maximum&&std::isfinite(maximum-minimum)&&std::isfinite(deadzone)&&deadzone>=0&&deadzone<1;}
 bool apply(double raw,double& output)const{
  if(!valid()||!std::isfinite(raw))return false;
  raw=std::clamp(raw,minimum,maximum);
  double v=raw>=center?(raw-center)/(maximum-center):(raw-center)/(center-minimum);
  double magnitude=std::abs(v);
  v=magnitude<=deadzone?0:std::copysign((magnitude-deadzone)/(1-deadzone),v);
  output=inverted?-v:v;return true;
 }
};
}
