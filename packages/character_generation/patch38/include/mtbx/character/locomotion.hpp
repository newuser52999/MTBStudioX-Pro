#pragma once
#include "mtbx/character/terrain_leg_ik.hpp"
#include <array>
#include <cstdint>
#include <span>

namespace mtbx::character {

enum class Gait { Walk, Run, Idle };

// Blend from the preceding gait to target over this many alternating steps.
// Repeating a gait holds it. An idle step lasts half a second at rate 1.
struct GaitSegment {
 Gait target{Gait::Idle};
 std::uint32_t steps{2};
};

// Times are in track seconds, before playback-rate scaling. Both endpoints
// need at least one planted foot. Leave 0.22 s before and 0.26 s after each
// flight for preparation and landing. These windows must not overlap.
struct Jump {
 double takeoff{};
 double landing{};
};

enum class JumpPhase { None, Preparation, Flight, Landing };

struct LocomotionTrack {
 std::span<const GaitSegment> segments{};
 std::span<const Jump> jumps{};
};

// Straight-line travel in terrain coordinates. Heading zero faces +Z,
// positive heading turns toward +X. Playback rate scales time and speed together.
struct LocomotionSettings {
 Gait gait{Gait::Walk};
 double start_x{1.0},start_z{1.0};
 double heading_degrees{};
 double playback_rate{1.0};
 FootContactSettings contact{};
 // Additional outward rotation for bulky torsos, measured from the normal
 // relaxed pose. Zero retains existing suit and gameplay motion.
 double arm_clearance_degrees{};
};

struct FootState {
 std::size_t joint{};
 bool planted{};
 procgen::Vec3 sole{};
 TerrainSurfaceSample ground{};
};

struct LocomotionFrame {
 SkeletonRootMotion motion{};
 std::array<FootState,2> feet{}; // left, right
 CharacterPose pose;
 JumpPhase jump_phase{JumpPhase::None};
 double forward_speed{}; // terrain units per playback second
};

// Absolute time from left touchdown. The generated humanoid's proportions
// determine stride and sole offsets. Invalid, out-of-bounds or unreachable
// frames leave output unchanged. No previous sample or fixed tick is needed.
[[nodiscard]] bool sample_locomotion(const procgen::CharacterRig& rig,
 const procgen::Terrain& terrain,const LocomotionSettings& settings,
 double seconds,LocomotionFrame& output);

// Start in settings.gait. After the last segment the final gait continues.
[[nodiscard]] bool sample_locomotion(const procgen::CharacterRig& rig,
 const procgen::Terrain& terrain,const LocomotionSettings& settings,
 const LocomotionTrack& track,double seconds,LocomotionFrame& output);

} // namespace mtbx::character
