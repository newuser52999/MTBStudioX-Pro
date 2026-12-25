#pragma once
// Builds a motion matching database from the procedural walk/run generator, so
// that no captured animation is needed. Each frame remembers where it came from:
// sample_locomotion() with that clip and time reproduces its pose.
#include "mtbx/character/locomotion.hpp"
#include "mtbx/character/motion_matching.hpp"

#include <span>
#include <string>
#include <vector>

namespace mtbx::character {

// Trajectory features look this far ahead, in equal thirds.
inline constexpr double motion_trajectory_seconds = 1.0;

struct LocomotionClip {
    Gait gait{Gait::Idle};  // gait before the first segment
    std::vector<GaitSegment> segments;
    double seconds{4.0};
};

struct LocomotionSource {
    std::uint32_t clip{0};
    double seconds{0.0};
};

struct LocomotionMotionSet {
    MotionDatabase database;
    std::vector<MotionFeatures> features;   // not normalised, one per frame
    std::vector<LocomotionSource> sources;  // one per frame
};

// Idle, walk and run, and the starts, stops and gait changes between them.
[[nodiscard]] std::vector<LocomotionClip> default_locomotion_clips();

// Samples every clip on flat ground. On failure output is left unchanged.
[[nodiscard]] bool build_locomotion_motion_set(const procgen::CharacterRig& rig,
    std::span<const LocomotionClip> clips, double frame_rate, LocomotionMotionSet& output,
    std::string& error);

// Asks for straight travel at forward_speed (terrain units per second), keeping
// the foot and hip state of the pose now playing.
[[nodiscard]] MotionFeatures locomotion_query(const MotionFeatures& current,
                                              double forward_speed) noexcept;

}  // namespace mtbx::character
