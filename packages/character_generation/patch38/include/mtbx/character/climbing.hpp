#pragma once
#include "mtbx/character/locomotion.hpp"

namespace mtbx::character {

// Feet start on a horizontal floor at origin, facing a vertical wall.
// The edge is distance ahead and rise above the floor, in world units.
struct ClimbPath {
 procgen::Vec3 origin{};
 double heading_degrees{},distance{},rise{};
};

enum class ClimbPhase { Reach, Brace, Pull, Mantle, Stand, Complete };
enum class Support { Free, Floor, Wall, Ledge };
struct ClimbFrame {
 ClimbPhase phase{};
 SkeletonRootMotion motion{};
 CharacterPose pose;
 std::array<Support,2> hands{},feet{}; // left, right
};

// The generated humanoid starts and finishes at rest. Progress is in [0,1].
// Invalid geometry or any missed target preserves the previous frame.
[[nodiscard]] bool sample_climb(const procgen::CharacterRig& rig,
 const ClimbPath& path,double progress,ClimbFrame& output);
}
