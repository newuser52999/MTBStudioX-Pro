#pragma once
#include "mtbx/character/terrain_leg_ik.hpp"

namespace mtbx::character::detail {
// World targets for both static contacts and moving swing feet.
struct LegTarget {
 std::size_t foot_joint{};
 procgen::Vec3 knee_pole{};
 procgen::Vec3 foot_position{};
 procgen::Vec3 up{};
};

// Local transforms come from build_local_pose on the same rig.
bool solve_leg_targets(const procgen::CharacterRig& rig,
 std::vector<LocalJointTransform>& local,std::span<const LegTarget> targets,
 CharacterPose& output);
}
