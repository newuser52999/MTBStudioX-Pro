#pragma once
#include "mtbx/character/character_animation_qa.hpp"
#include <cstddef>
#include <string>
#include <vector>

namespace mtbx::character {

struct AnimationRepairLimits {
 std::size_t max_samples{10000U};
 double translation_spike_threshold{0.25};
 double rotation_spike_threshold_radians{0.75};
 double foot_lock_drift_threshold{0.02};
 double maximum_root_correction{0.25};
 double ground_penetration_tolerance{0.005};
 double maximum_vertical_correction{0.15};
};

struct AnimationRepairResult {
 bool success{false};
 std::vector<AnimationPoseSample> repaired_samples;
 std::size_t repaired_joint_translations{0U};
 std::size_t repaired_joint_rotations{0U};
 std::size_t foot_lock_corrected_samples{0U};
 std::vector<std::size_t> repaired_sample_indices;
 std::string detail;
};

// Explicit opt-in conservative repair for isolated interior translation spikes.
// Only a joint translation that deviates from frame-time interpolation between
// its immediate neighbours by more than the threshold is changed. Endpoints,
// rotations, scales, contact metadata and original samples are preserved.
[[nodiscard]] AnimationRepairResult repair_isolated_translation_spikes(
    const std::vector<AnimationPoseSample>&,
    const AnimationRepairLimits& = {});

// Uses shortest-arc quaternion SLERP between neighbouring frames. The
// threshold is angular deviation in radians; source samples are immutable.
[[nodiscard]] AnimationRepairResult repair_isolated_rotation_spikes(
    const std::vector<AnimationPoseSample>&,
    const AnimationRepairLimits& = {});

// Applies a bounded global XZ translation offset to all joint transforms for
// contact samples, keeping supplied foot vertices anchored to their prior
// evaluated positions. Explicit contact flags and foot vertex IDs are required.
[[nodiscard]] AnimationRepairResult repair_foot_lock_drift(
    const CharacterMesh&, const std::vector<AnimationPoseSample>&,
    const AnimationRepairLimits& = {});

// Corrects below-ground contact feet by a bounded global vertical offset.
// Requires explicit contact flags, foot vertex indices and per-sample ground height.
[[nodiscard]] AnimationRepairResult repair_ground_penetration(
    const CharacterMesh&, const std::vector<AnimationPoseSample>&,
    const AnimationRepairLimits& = {});

} // namespace mtbx::character
