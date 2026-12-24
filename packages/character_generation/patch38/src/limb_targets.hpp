#pragma once
#include "mtbx/character/terrain_leg_ik.hpp"
#include <optional>

namespace mtbx::character::detail {
bool aim(Quaternion current,procgen::Vec3 from,procgen::Vec3 to,Quaternion& result);

// Four joints from hip to foot or shoulder to hand. A grip specifies
// the wrist orientation, while a shoe aligns with the surface normal.
struct LimbTarget {
 std::size_t tip{};
 procgen::Vec3 pole{};
 procgen::Vec3 position{};
 procgen::Vec3 up{};
 std::optional<Quaternion> wrist{};
};

// Local transforms come from build_local_pose on the same rig.
bool solve_limb_targets(const procgen::CharacterRig& rig,
 std::vector<LocalJointTransform>& local,std::span<const LimbTarget> targets,
 CharacterPose& output);
}
