#pragma once
#include "mtbx/procgen/generation.hpp"
#include <cstdint>
#include <string>
namespace mtbx::character {
enum class CreatureKind : std::uint8_t { Quadruped, Bird, Serpent, Insect };
struct CreatureRecipe {
 CreatureKind kind{CreatureKind::Quadruped};
 double body_length{1.4};
 double body_height{0.8};
 double body_width{0.55};
 double leg_length{0.65};
 double neck_length{0.25};
 double tail_length{0.5};
 double appendage_span{1.2};
 std::uint8_t body_segments{4};
 std::uint8_t tail_segments{3};
 std::uint8_t neck_segments{2};
};
enum class CreatureError : std::uint8_t {
 None, InvalidDimensions, InvalidSegments, UnsupportedKind, JointLimit
};
struct CreatureStatus {
 CreatureError error{CreatureError::None};
 std::string detail;
 [[nodiscard]] explicit operator bool() const noexcept { return error==CreatureError::None; }
};
struct CreatureRigResult {
 CreatureStatus status{};
 procgen::CharacterRig rig{};
};
[[nodiscard]] CreatureRigResult generate_creature_rig(const CreatureRecipe&);
[[nodiscard]] bool validate_creature_rig(const procgen::CharacterRig&) noexcept;
} // namespace mtbx::character
