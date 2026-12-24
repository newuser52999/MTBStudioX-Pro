#pragma once
#include "mtbx/procgen/generation.hpp"
#include <algorithm>
#include <cmath>
namespace mtbx::character {
struct TwoBoneIkInput {
 procgen::Vec3 root{};
 procgen::Vec3 target{};
 procgen::Vec3 pole{};
 double upper_length{1.0};
 double lower_length{1.0};
};
struct TwoBoneIkSolution {
 procgen::Vec3 middle{};
 procgen::Vec3 end{};
 double solved_distance{0.0};
 bool target_clamped{false};
};
inline bool finite_ik_vec3(procgen::Vec3 v) noexcept {
 return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);
}
inline double ik_dot(procgen::Vec3 a,procgen::Vec3 b) noexcept {
 return a.x*b.x+a.y*b.y+a.z*b.z;
}
inline procgen::Vec3 ik_sub(procgen::Vec3 a,procgen::Vec3 b) noexcept {
 return {a.x-b.x,a.y-b.y,a.z-b.z};
}
inline procgen::Vec3 ik_add_scaled(procgen::Vec3 a,procgen::Vec3 b,double s) noexcept {
 return {a.x+b.x*s,a.y+b.y*s,a.z+b.z*s};
}
inline procgen::Vec3 ik_cross(procgen::Vec3 a,procgen::Vec3 b) noexcept {
 return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
inline double ik_length(procgen::Vec3 v) noexcept {
 return std::hypot(v.x,v.y,v.z);
}
// Deterministic positional solver for a two-segment arm or leg.
// pole is a world-space point indicating the preferred bend direction.
inline bool solve_two_bone_ik(const TwoBoneIkInput& input,
                              TwoBoneIkSolution& output) noexcept {
 constexpr double epsilon=1.0e-8;
 if(!finite_ik_vec3(input.root)||!finite_ik_vec3(input.target)||
    !finite_ik_vec3(input.pole)||!std::isfinite(input.upper_length)||
    !std::isfinite(input.lower_length)||input.upper_length<=epsilon||
    input.lower_length<=epsilon||input.upper_length>1.0e6||
    input.lower_length>1.0e6) return false;
 const procgen::Vec3 to_target=ik_sub(input.target,input.root);
 if(!finite_ik_vec3(to_target)) return false;
 const double raw_distance=ik_length(to_target);
 if(!std::isfinite(raw_distance)) return false;
 procgen::Vec3 direction=raw_distance>epsilon?
  procgen::Vec3{to_target.x/raw_distance,to_target.y/raw_distance,to_target.z/raw_distance}:
  procgen::Vec3{1.0,0.0,0.0};
 const double minimum=std::abs(input.upper_length-input.lower_length)+epsilon;
 const double maximum=input.upper_length+input.lower_length-epsilon;
 if(minimum>maximum) return false;
 const double distance=std::clamp(raw_distance,minimum,maximum);
 procgen::Vec3 bend=ik_sub(input.pole,input.root);
 if(!finite_ik_vec3(bend)) return false;
 const double raw_bend_length=ik_length(bend);
 if(!std::isfinite(raw_bend_length)) return false;
 if(raw_bend_length>epsilon) {
  bend={bend.x/raw_bend_length,bend.y/raw_bend_length,bend.z/raw_bend_length};
  const double projection=ik_dot(bend,direction);
  if(!std::isfinite(projection)) return false;
  bend={bend.x-direction.x*projection,bend.y-direction.y*projection,
        bend.z-direction.z*projection};
 }
 double bend_length=ik_length(bend);
 if(!std::isfinite(bend_length)) return false;
 if(bend_length<=epsilon) {
  const procgen::Vec3 axis=std::abs(direction.x)<=std::abs(direction.y)&&
   std::abs(direction.x)<=std::abs(direction.z)?procgen::Vec3{1,0,0}:
   (std::abs(direction.y)<=std::abs(direction.z)?procgen::Vec3{0,1,0}:
    procgen::Vec3{0,0,1});
  bend=ik_cross(direction,axis);
  bend_length=ik_length(bend);
  if(!std::isfinite(bend_length)||bend_length<=epsilon) return false;
 }
 bend={bend.x/bend_length,bend.y/bend_length,bend.z/bend_length};
 const double along=(input.upper_length*input.upper_length-
  input.lower_length*input.lower_length+distance*distance)/(2.0*distance);
 const double height_squared=input.upper_length*input.upper_length-along*along;
 if(!std::isfinite(along)||!std::isfinite(height_squared)) return false;
 const double height=std::sqrt(std::max(0.0,height_squared));
 TwoBoneIkSolution candidate{};
 candidate.middle=ik_add_scaled(ik_add_scaled(input.root,direction,along),bend,height);
 candidate.end=ik_add_scaled(input.root,direction,distance);
 candidate.solved_distance=distance;
 candidate.target_clamped=std::abs(distance-raw_distance)>epsilon;
 if(!finite_ik_vec3(candidate.middle)||!finite_ik_vec3(candidate.end)) return false;
 const double upper_error=std::abs(ik_length(ik_sub(candidate.middle,input.root))-input.upper_length);
 const double lower_error=std::abs(ik_length(ik_sub(candidate.end,candidate.middle))-input.lower_length);
 if(!std::isfinite(upper_error)||!std::isfinite(lower_error)||
    upper_error>1.0e-6||lower_error>1.0e-6) return false;
 output=candidate;
 return true;
}
} // namespace mtbx::character
