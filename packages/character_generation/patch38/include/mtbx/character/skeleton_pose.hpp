#pragma once
#include "mtbx/procgen/generation.hpp"
#include "mtbx/character/hand_pose_binding.hpp"
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtbx::character {

struct Quaternion {
 double x{0.0},y{0.0},z{0.0},w{1.0};
};
struct LocalJointTransform {
 std::int32_t parent_index{-1};
 procgen::Vec3 translation{};
 Quaternion rotation{};
 procgen::Vec3 scale{1.0,1.0,1.0};
};

struct WorldJointTransform {
 procgen::Vec3 position{};
 Quaternion rotation{};
 procgen::Vec3 scale{1.0,1.0,1.0};
};

struct SkeletonPoseLimits {
 std::size_t max_joints{1024U};
 double quaternion_tolerance{1.0e-5};
 double minimum_scale{1.0e-8};
};

struct SkeletonPoseResult {
 bool success{false};
 std::vector<WorldJointTransform> world;
 std::size_t root_count{0U};
 std::string detail;
};

// Deterministic parent-before-child forward kinematics. Parent indices must
// refer to earlier entries or -1 for roots. Input is immutable. The routine
// returns world-space TRS transforms and rejects malformed/cyclic order,
// non-finite values, non-unit quaternions and near-zero scales.
[[nodiscard]] SkeletonPoseResult evaluate_skeleton_pose(
    const std::vector<LocalJointTransform>&,
    const SkeletonPoseLimits& = {});

struct SkeletonRootMotion {
 procgen::Vec3 translation{};
 double pitch_degrees{0.0};
 double yaw_degrees{0.0};
 double roll_degrees{0.0};
};
inline Quaternion multiply(Quaternion a,Quaternion b) noexcept {
 return {a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
         a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,
         a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,
         a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};
}
inline Quaternion normalized(Quaternion q) noexcept {
 const double n=std::sqrt(q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w);
 if(!std::isfinite(n)||n<=1.0e-15) return {};
 return {q.x/n,q.y/n,q.z/n,q.w/n};
}
inline Quaternion quaternion_from_euler_degrees(double pitch,double yaw,double roll) noexcept {
 constexpr double k=0.0087266462599716478846;
 const double hp=pitch*k,hy=yaw*k,hr=roll*k;
 const double cp=std::cos(hp),sp=std::sin(hp);
 const double cy=std::cos(hy),sy=std::sin(hy);
 const double cr=std::cos(hr),sr=std::sin(hr);
 return normalized({sp*cy*cr-cp*sy*sr,
                    cp*sy*cr+sp*cy*sr,
                    cp*cy*sr-sp*sy*cr,
                    cp*cy*cr+sp*sy*sr});
}
inline procgen::Vec3 rotate(Quaternion q,procgen::Vec3 v) noexcept {
 const Quaternion p{v.x,v.y,v.z,0.0};
 const Quaternion conjugate{-q.x,-q.y,-q.z,q.w};
 const Quaternion r=multiply(multiply(q,p),conjugate);
 return {r.x,r.y,r.z};
}
inline bool finite_vec3(procgen::Vec3 v) noexcept {
 return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);
}
// Converts generated bind positions and Euler channels to local TRS and
// delegates to the same evaluator. Output is committed only on success.
[[nodiscard]] bool evaluate_skeleton_pose(const procgen::CharacterRig& rig,
 const std::vector<JointLocalRotation>& local_rotations,
 const SkeletonRootMotion& root_motion,
 std::vector<WorldJointTransform>& output);
} // namespace mtbx::character
