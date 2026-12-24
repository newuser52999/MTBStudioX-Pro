#pragma once
#include "mtbx/character/locomotion.hpp"

namespace mtbx::character {
inline constexpr double physics_step=1.0/60.0;

// Centre and rotation at the start of this tick. Displacement is the
// translation over one tick, shared by every body in the world.
struct Solid3D {
 std::uint64_t id{};
 procgen::Vec3 center{},half_extent{};
 Quaternion rotation{};
 procgen::Vec3 displacement{};
};
using World3D=std::span<const Solid3D>;

struct CharacterBody {
 procgen::Vec3 feet{};             // bottom centre of the upright capsule
 procgen::Vec3 velocity{};         // metres/s relative to support
 double radius{.34},height{2.08};
 std::uint64_t support{};          // zero in flight
};
struct Contacts3D {
 bool wall{},ceiling{};
 procgen::Vec3 ground_normal{};
 std::uint64_t first_hit{};
};

// Set X/Z velocity for travel and positive Y for takeoff. Applies gravity,
// platform carry and sliding. Invalid input, overlap or crushing fails
// without changing either output. Advance the world only after success.
[[nodiscard]] bool advance_character_3d(World3D world,CharacterBody& body,Contacts3D& contacts);

// Sample the existing gait in the body's frame on a level surface. The
// caller advances gait time from actual travel and chooses heading in degrees.
[[nodiscard]] bool sample_body_gait(const procgen::CharacterRig&,const CharacterBody&,
 Gait,double heading,double seconds,LocomotionFrame&);
// An idle-to-walk segment blends out of the exact recovered pose.
[[nodiscard]] bool sample_body_gait(const procgen::CharacterRig&,const CharacterBody&,
 Gait,std::span<const GaitSegment>,double heading,double seconds,LocomotionFrame&);
}
