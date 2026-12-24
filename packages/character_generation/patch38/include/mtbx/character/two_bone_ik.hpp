#pragma once
#include "mtbx/procgen/generation.hpp"
#include <cmath>
namespace mtbx::character {
struct TwoBoneIkInput {
 procgen::Vec3 root{};
 procgen::Vec3 target{};
 procgen::Vec3 pole{};
 double upper_length{1.0};
 double lower_length{1.0};
 double minimum_reach_epsilon{1.0e-8};
};
struct TwoBoneIkSolution {
 procgen::Vec3 middle{};
 procgen::Vec3 end{};
 double solved_distance{0.0};
 bool target_clamped{false};
 double requested_distance{0.0};
 double end_effector_error{0.0};
};
inline bool finite_ik_vec3(procgen::Vec3 v) noexcept {
 return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);
}
inline double ik_dot(procgen::Vec3 a,procgen::Vec3 b) noexcept {
 return a.x*b.x+a.y*b.y+a.z*b.z;
}
inline procgen::Vec3 ik_sub(procgen::Vec3 a,procgen::Vec3 b) noexcept {
 return {a.x-b.x,a.y-b.y,a.z-b.z};
}
inline procgen::Vec3 ik_add_scaled(procgen::Vec3 a,procgen::Vec3 b,double s) noexcept {
 return {a.x+b.x*s,a.y+b.y*s,a.z+b.z*s};
}
inline procgen::Vec3 ik_cross(procgen::Vec3 a,procgen::Vec3 b) noexcept {
 return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
inline double ik_length(procgen::Vec3 v) noexcept {
 return std::hypot(v.x,v.y,v.z);
}
// Deterministic positional solver for a two-segment arm or leg.
// pole is a world-space point indicating the preferred bend direction.
// A rejected input leaves output unchanged.
[[nodiscard]] bool solve_two_bone_ik(const TwoBoneIkInput& input,
                              TwoBoneIkSolution& output) noexcept;
} // namespace mtbx::character
