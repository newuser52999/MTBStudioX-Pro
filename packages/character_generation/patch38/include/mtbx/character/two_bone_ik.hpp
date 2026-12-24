#pragma once
#include "mtbx/character/character_mesh.hpp"
#include <cstddef>
#include <string>

namespace mtbx::character {

struct TwoBoneIkInput {
 procgen::Vec3 root{};
 procgen::Vec3 mid{};
 procgen::Vec3 end{};
 procgen::Vec3 target{};
 procgen::Vec3 pole{};
 double minimum_reach_epsilon{1.0e-6};
};

struct TwoBoneIkResult {
 bool success{false};
 procgen::Vec3 root{};
 procgen::Vec3 mid{};
 procgen::Vec3 end{};
 bool target_clamped{false};
 double requested_distance{0.0};
 double solved_distance{0.0};
 double end_effector_error{0.0};
 std::string detail;
};

// Analytic, deterministic two-segment IK. Pole chooses the bend plane.
// Input joint positions are bind/current pose positions in one coordinate space.
// The solver returns candidate positions only; it never mutates a skeleton.
[[nodiscard]] TwoBoneIkResult solve_two_bone_ik(const TwoBoneIkInput&);

} // namespace mtbx::character
