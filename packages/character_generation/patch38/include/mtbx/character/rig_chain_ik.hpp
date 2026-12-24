#pragma once
#include "mtbx/character/two_bone_ik.hpp"
#include <cstddef>
#include <string>
#include <vector>

namespace mtbx::character {

struct RigChainIkInput {
 std::vector<procgen::Vec3> joint_positions;
 std::size_t root_joint{0U};
 std::size_t middle_joint{0U};
 std::size_t end_joint{0U};
 procgen::Vec3 target{};
 procgen::Vec3 pole{};
 double minimum_reach_epsilon{1.0e-6};
};

struct RigChainIkResult {
 bool success{false};
 std::vector<procgen::Vec3> candidate_joint_positions;
 TwoBoneIkSolution chain_solution{};
 std::string detail;
};

// Applies the analytic two-bone result to an explicit three-joint chain in a
// copied pose-position array. Joint indices must be distinct and in range.
// All unrelated joints remain bit-for-bit unchanged; input is never mutated.
// Positions and target/pole must be in the same coordinate space.
[[nodiscard]] RigChainIkResult solve_rig_chain_ik(const RigChainIkInput&);

} // namespace mtbx::character
