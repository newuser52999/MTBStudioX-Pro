#pragma once
#include "mtbx/character/character_animation_qa.hpp"
#include <cstddef>
#include <string>
#include <vector>

namespace mtbx::character {

struct AnimationRepairLimits {
 std::size_t max_samples{10000U};
 double translation_spike_threshold{0.25};
};

struct AnimationRepairResult {
 bool success{false};
 std::vector<AnimationPoseSample> repaired_samples;
 std::size_t repaired_joint_translations{0U};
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

} // namespace mtbx::character
