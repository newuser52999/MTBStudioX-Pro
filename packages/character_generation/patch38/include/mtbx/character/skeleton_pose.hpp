#pragma once
#include "mtbx/procgen/generation.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtbx::character {

struct LocalJointTransform {
 std::int32_t parent_index{-1};
 procgen::Vec3 translation{};
 std::array<double,4> rotation{0.0,0.0,0.0,1.0};
 procgen::Vec3 scale{1.0,1.0,1.0};
};

struct WorldJointTransform {
 procgen::Vec3 position{};
 std::array<double,4> rotation{0.0,0.0,0.0,1.0};
 procgen::Vec3 scale{1.0,1.0,1.0};
};

struct SkeletonPoseLimits {
 std::size_t max_joints{1024U};
 double quaternion_tolerance{1.0e-5};
 double minimum_scale{1.0e-8};
};

struct SkeletonPoseResult {
 bool success{false};
 std::vector<WorldJointTransform> world;
 std::size_t root_count{0U};
 std::string detail;
};

// Deterministic parent-before-child forward kinematics. Parent indices must
// refer to earlier entries or -1 for roots. Input is immutable. The routine
// returns world-space TRS transforms and rejects malformed/cyclic order,
// non-finite values, non-unit quaternions and near-zero scales.
[[nodiscard]] SkeletonPoseResult evaluate_skeleton_pose(
    const std::vector<LocalJointTransform>&,
    const SkeletonPoseLimits& = {});

} // namespace mtbx::character
