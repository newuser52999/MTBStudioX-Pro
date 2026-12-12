#pragma once
// MTBStudioX Pro: original project-owned survival horror camera/debug policy.
// This does not inject into or modify external games.
#include <algorithm>
#include <cmath>

namespace mtb::survival {
enum class CameraMode { Fixed, Follow, FirstPerson, FreeDebug };
class CameraPolicy {
 CameraMode mode_=CameraMode::Fixed;
 double fov_degrees_=70.0;
 double time_scale_=1.0;
 bool developer_access_=false;
public:
 CameraMode mode() const { return mode_; }
 double fov_degrees() const { return fov_degrees_; }
 double time_scale() const { return time_scale_; }
 bool developer_access() const { return developer_access_; }
 void set_developer_access(bool enabled) {
  developer_access_=enabled;
  if(!enabled) {
   if(mode_==CameraMode::FreeDebug)mode_=CameraMode::Fixed;
   time_scale_=1.0;
  }
 }
 bool select(CameraMode requested) {
  switch(requested) {
   case CameraMode::Fixed:
   case CameraMode::Follow:
   case CameraMode::FirstPerson: mode_=requested;return true;
   case CameraMode::FreeDebug:
    if(!developer_access_)return false;
    mode_=requested;return true;
  }
  return false;
 }
 bool set_fov(double value) {
  if(!std::isfinite(value))return false;
  fov_degrees_=std::clamp(value,30.0,120.0);return true;
 }
 bool set_time_scale(double value) {
  if(!developer_access_||!std::isfinite(value))return false;
  time_scale_=std::clamp(value,0.05,4.0);return true;
 }
};
}
