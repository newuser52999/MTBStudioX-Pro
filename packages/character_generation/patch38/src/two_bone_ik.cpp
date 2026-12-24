#include "mtbx/character/two_bone_ik.hpp"
#include <algorithm>

namespace mtbx::character {
bool solve_two_bone_ik(const TwoBoneIkInput& input,
                              TwoBoneIkSolution& output) noexcept {
 const double epsilon=input.minimum_reach_epsilon;
 if(!std::isfinite(epsilon)||epsilon<=0.0) return false;
 constexpr double direction_tolerance=1.0e-10;
 if(!finite_ik_vec3(input.root)||!finite_ik_vec3(input.target)||
    !finite_ik_vec3(input.pole)||!std::isfinite(input.upper_length)||
    !std::isfinite(input.lower_length)||input.upper_length<=epsilon||
    input.lower_length<=epsilon||input.upper_length>1.0e6||
    input.lower_length>1.0e6) return false;
 const procgen::Vec3 to_target=ik_sub(input.target,input.root);
 if(!finite_ik_vec3(to_target)) return false;
 const double raw_distance=ik_length(to_target);
 if(!std::isfinite(raw_distance)) return false;
 procgen::Vec3 direction=raw_distance>0.0?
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
 if(raw_bend_length>direction_tolerance) {
  bend={bend.x/raw_bend_length,bend.y/raw_bend_length,bend.z/raw_bend_length};
  const double projection=ik_dot(bend,direction);
  if(!std::isfinite(projection)) return false;
  bend={bend.x-direction.x*projection,bend.y-direction.y*projection,
        bend.z-direction.z*projection};
 }
 double bend_length=ik_length(bend);
 if(!std::isfinite(bend_length)) return false;
 if(bend_length<=direction_tolerance) {
  const procgen::Vec3 axis=std::abs(direction.x)<=std::abs(direction.y)&&
   std::abs(direction.x)<=std::abs(direction.z)?procgen::Vec3{1,0,0}:
   (std::abs(direction.y)<=std::abs(direction.z)?procgen::Vec3{0,1,0}:
    procgen::Vec3{0,0,1});
  bend=ik_cross(direction,axis);
  bend_length=ik_length(bend);
  if(!std::isfinite(bend_length)||bend_length<=direction_tolerance) return false;
 }
 bend={bend.x/bend_length,bend.y/bend_length,bend.z/bend_length};
 const double along=((input.upper_length-input.lower_length)*
  (input.upper_length+input.lower_length)+distance*distance)/(2.0*distance);
 const double height_squared=input.upper_length*input.upper_length-along*along;
 if(!std::isfinite(along)||!std::isfinite(height_squared)) return false;
 const double height=std::sqrt(std::max(0.0,height_squared));
 TwoBoneIkSolution candidate{};
 candidate.middle=ik_add_scaled(ik_add_scaled(input.root,direction,along),bend,height);
 candidate.end=ik_add_scaled(input.root,direction,distance);
 candidate.solved_distance=distance;
 candidate.requested_distance=raw_distance;
 candidate.target_clamped=raw_distance<minimum||raw_distance>maximum;
 candidate.end_effector_error=ik_length(ik_sub(candidate.end,input.target));
 if(!std::isfinite(candidate.end_effector_error)) return false;
 if(!finite_ik_vec3(candidate.middle)||!finite_ik_vec3(candidate.end)) return false;
 const double upper_error=std::abs(ik_length(ik_sub(candidate.middle,input.root))-input.upper_length);
 const double lower_error=std::abs(ik_length(ik_sub(candidate.end,candidate.middle))-input.lower_length);
 if(!std::isfinite(upper_error)||!std::isfinite(lower_error)||
    upper_error>1.0e-6||lower_error>1.0e-6) return false;
 output=candidate;
 return true;
}
} // namespace mtbx::character
