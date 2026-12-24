#include "mtbx/character/two_bone_ik.hpp"
#include <algorithm>
#include <cmath>

namespace mtbx::character {
namespace {
using Vec=procgen::Vec3;
bool finite(double v) noexcept { return std::isfinite(v); }
bool finite_vec(const Vec& v) noexcept { return finite(v.x)&&finite(v.y)&&finite(v.z); }
Vec add(const Vec& a,const Vec& b) noexcept { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
Vec sub(const Vec& a,const Vec& b) noexcept { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
Vec mul(const Vec& a,double s) noexcept { return {a.x*s,a.y*s,a.z*s}; }
double dot(const Vec& a,const Vec& b) noexcept { return a.x*b.x+a.y*b.y+a.z*b.z; }
Vec cross(const Vec& a,const Vec& b) noexcept {
 return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
double length(const Vec& a) noexcept { return std::hypot(a.x,a.y,a.z); }
}
TwoBoneIkResult solve_two_bone_ik(const TwoBoneIkInput& input) {
 TwoBoneIkResult result;
 result.root=input.root;
 if(!finite_vec(input.root)||!finite_vec(input.mid)||!finite_vec(input.end)||
    !finite_vec(input.target)||!finite_vec(input.pole)||
    !finite(input.minimum_reach_epsilon)||input.minimum_reach_epsilon<=0.0) {
  result.detail="IK input contains non-finite coordinates or an invalid reach epsilon.";
  return result;
 }
 const double upper=length(sub(input.mid,input.root));
 const double lower=length(sub(input.end,input.mid));
 if(!finite(upper)||!finite(lower)||upper<=input.minimum_reach_epsilon||
    lower<=input.minimum_reach_epsilon) {
  result.detail="IK segment lengths must be finite and non-zero.";
  return result;
 }
 const Vec offset=sub(input.target,input.root);
 const double requested=length(offset);
 if(!finite(requested)) {
  result.detail="IK target distance is non-finite.";
  return result;
 }
 result.requested_distance=requested;
 Vec direction{};
 if(requested>input.minimum_reach_epsilon) direction=mul(offset,1.0/requested);
 else {
  const Vec fallback=sub(input.end,input.root);
  const double fallback_length=length(fallback);
  if(fallback_length<=input.minimum_reach_epsilon) {
   result.detail="IK target coincides with root and current chain has no usable direction.";
   return result;
  }
  direction=mul(fallback,1.0/fallback_length);
 }
 const double minimum=std::abs(upper-lower)+input.minimum_reach_epsilon;
 const double maximum=upper+lower-input.minimum_reach_epsilon;
 if(!finite(minimum)||!finite(maximum)||minimum>maximum) {
  result.detail="IK chain is too short or degenerate for the requested numerical tolerance.";
  return result;
 }
 const double distance=std::clamp(requested,minimum,maximum);
 result.target_clamped=std::abs(distance-requested)>input.minimum_reach_epsilon;
 result.solved_distance=distance;
 const Vec pole_offset=sub(input.pole,input.root);
 const Vec projected=sub(pole_offset,mul(direction,dot(pole_offset,direction)));
 double projected_length=length(projected);
 Vec bend{};
 if(!finite(projected_length)||projected_length<=input.minimum_reach_epsilon) {
  const Vec axis=std::abs(direction.x)<0.8?Vec{1.0,0.0,0.0}:Vec{0.0,1.0,0.0};
  const Vec fallback=cross(direction,axis);
  projected_length=length(fallback);
  if(!finite(projected_length)||projected_length<=input.minimum_reach_epsilon) {
   result.detail="Could not construct a stable IK bend direction.";
   return result;
  }
  bend=mul(fallback,1.0/projected_length);
 } else bend=mul(projected,1.0/projected_length);
 const double along=(upper*upper-lower*lower+distance*distance)/(2.0*distance);
 double height_squared=upper*upper-along*along;
 if(!finite(along)||!finite(height_squared)||height_squared< -1.0e-8) {
  result.detail="IK law-of-cosines solution is numerically invalid.";
  return result;
 }
 height_squared=std::max(0.0,height_squared);
 result.mid=add(add(input.root,mul(direction,along)),mul(bend,std::sqrt(height_squared)));
 result.end=add(input.root,mul(direction,distance));
 result.end_effector_error=length(sub(result.end,input.target));
 if(!finite_vec(result.mid)||!finite_vec(result.end)||!finite(result.end_effector_error)) {
  result.detail="IK produced a non-finite candidate pose.";
  return result;
 }
 result.success=true;
 result.detail=result.target_clamped
  ?"IK candidate solved at the nearest reachable point; target was outside the chain reach."
  :"IK candidate solved within chain reach.";
 return result;
}
} // namespace mtbx::character
