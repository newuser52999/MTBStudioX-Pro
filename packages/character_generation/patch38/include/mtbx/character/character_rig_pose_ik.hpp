#pragma once
#include "mtbx/character/skeletal_pose.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <cstddef>
#include <string>
#include <vector>

namespace mtbx::character {

struct CharacterRigPoseIkResult {
 bool success{false};
 std::vector<WorldJointTransform> candidate_world_pose;
 TwoBoneIkSolution chain_solution{};
 std::string detail;
};

// Evaluate the actual CharacterRig hierarchy, solve a selected parent-child
// limb chain in world space, and return an updated world-pose candidate.
// The source local rotations and rig are immutable. Root/middle/end must form
// a direct three-joint chain. World rotations for the upper and lower limb
// joints are adjusted by shortest-arc swing quaternions.
[[nodiscard]] CharacterRigPoseIkResult solve_character_rig_pose_ik(
    const procgen::CharacterRig&,
    const std::vector<JointLocalRotation>&,
    const SkeletonRootMotion&,
    std::size_t root_joint,
    std::size_t middle_joint,
    std::size_t end_joint,
    const procgen::Vec3& target,
    const procgen::Vec3& pole);

} // namespace mtbx::character
