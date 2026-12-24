#pragma once
#include "mtbx/character/character_deformation.hpp"
#include <cstddef>
#include <cstdint>
#include <vector>

namespace mtbx::character {

struct AnimationPoseSample {
 std::uint64_t frame_index{0U};
 std::vector<JointPoseTransform> joints;
 std::size_t left_foot_vertex{static_cast<std::size_t>(-1)};
 std::size_t right_foot_vertex{static_cast<std::size_t>(-1)};
 bool left_foot_in_contact{false};
 bool right_foot_in_contact{false};
 double ground_height{0.0};
};

struct AnimationQaLimits {
 DeformationLimits deformation{};
 double ground_penetration_tolerance{0.005};
 double foot_lock_drift_tolerance{0.02};
 std::size_t max_samples{10000U};
};

enum class AnimationQaDefect : std::uint8_t {
 InvalidSequence, DeformationFailure, GroundPenetration,
 FootLockDrift, NonMonotonicFrames
};

struct AnimationQaFinding {
 AnimationQaDefect defect{AnimationQaDefect::InvalidSequence};
 std::size_t sample_index{0U};
 std::size_t element_index{0U};
 double measured_value{0.0};
 double threshold{0.0};
};

struct AnimationQaReport {
 bool valid{false};
 std::vector<AnimationQaFinding> findings;
 std::size_t evaluated_samples{0U};
 std::size_t deformation_failures{0U};
 std::size_t ground_penetrations{0U};
 std::size_t foot_lock_violations{0U};
 double maximum_foot_lock_drift{0.0};
};

// Samples are evaluated in order; world Y is up. Foot contact flags must be
// supplied by the animation/contact system, not guessed by this validator.
// This performs QA only and never changes clips, poses or source meshes.
[[nodiscard]] AnimationQaReport evaluate_animation_sequence(
    const CharacterMesh&, const std::vector<AnimationPoseSample>&,
    const AnimationQaLimits& = {});

} // namespace mtbx::character
