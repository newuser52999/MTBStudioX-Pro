#pragma once
#include "mtbx/character/locomotion.hpp"
#include "limb_targets.hpp"

namespace mtbx::character::detail {
struct LegReach {
 procgen::Vec3 hip_offset;
 double length{};
 double ankle_height{};

 // Vertical reach remaining after the horizontal stride. Negative means
 // the ankle is already out of range in the horizontal plane.
 double vertical(procgen::Vec3 root,procgen::Vec3 ankle) const {
  const double d=std::hypot(ankle.x-(root.x+hip_offset.x),ankle.z-(root.z+hip_offset.z));
  if(!std::isfinite(d)||!std::isfinite(length)||d>=length) return -1.0;
  return std::sqrt((length-d)*(length+d));
 }
};

// Contact and torso targets before a single shared FK/IK evaluation.
struct PosePlan {
 LocomotionFrame frame;
 std::array<LimbTarget,2> targets{};
 std::array<LegReach,2> legs{};
 double minimum_y{};
 double lean{},twist{},swing{},flex{},arm_bias{};
};

inline constexpr double preparation_seconds=0.22;
inline constexpr double recovery_seconds=0.26;

bool apply_jump(const procgen::Terrain& terrain,const LocomotionSettings& settings,
                const Jump& jump,double time,double length,
                const PosePlan& start,const PosePlan& end,PosePlan& plan);
}
