#pragma once
#include "mtbx/character/character_deformation.hpp"
#include "mtbx/character/skeleton_pose.hpp"
#include "mtbx/character/terrain_foot_contact.hpp"
#include <span>

namespace mtbx::character {

// The foot's three parents are the ankle, knee and hip, in that order.
// X/Z and the knee pole are world coordinates. The sole lies below the
// foot pivot along its local -Y axis. Omit a foot during its swing phase.
struct FootPlant {
 std::size_t foot_joint{};
 double x{},z{};
 procgen::Vec3 knee_pole{};
 double pivot_to_sole{};
 FootContactSettings contact{};
};

struct CharacterPose {
 std::vector<WorldJointTransform> world;
 std::vector<JointPoseTransform> skinning;
};

// Evaluates the generated rig, solves up to two disjoint planted legs and
// returns transforms for evaluate_character_deformation. Unreachable or
// invalid contacts reject the whole frame and leave output unchanged.
[[nodiscard]] bool evaluate_terrain_pose(const procgen::CharacterRig& rig,
 const std::vector<JointLocalRotation>& rotations,const SkeletonRootMotion& motion,
 const procgen::Terrain& terrain,std::span<const FootPlant> plants,CharacterPose& output);

} // namespace mtbx::character
