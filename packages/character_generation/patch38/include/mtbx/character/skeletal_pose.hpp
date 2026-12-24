#pragma once
#include "mtbx/character/hand_pose_binding.hpp"
#include "mtbx/procgen/generation.hpp"
#include <cmath>
#include <cstddef>
#include <vector>
namespace mtbx::character {
struct Quaternion {
 double x{0.0},y{0.0},z{0.0},w{1.0};
};
struct WorldJointTransform {
 procgen::Vec3 position{};
 Quaternion rotation{};
};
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
 return normalized({sr*cp*cy-cr*sp*sy,
                    cr*sp*cy+sr*cp*sy,
                    cr*cp*sy-sr*sp*cy,
                    cr*cp*cy+sr*sp*sy});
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
inline bool evaluate_skeleton_pose(const procgen::CharacterRig& rig,
 const std::vector<JointLocalRotation>& local_rotations,
 const SkeletonRootMotion& root_motion,
 std::vector<WorldJointTransform>& output) {
 const std::size_t count=rig.joints.size();
 if(count==0U||local_rotations.size()!=count||!finite_vec3(root_motion.translation)||
    !std::isfinite(root_motion.pitch_degrees)||!std::isfinite(root_motion.yaw_degrees)||
    !std::isfinite(root_motion.roll_degrees)||std::abs(root_motion.pitch_degrees)>3600.0||
    std::abs(root_motion.yaw_degrees)>3600.0||std::abs(root_motion.roll_degrees)>3600.0)
  return false;
 for(std::size_t i=0;i<count;++i) {
  const auto& joint=rig.joints[i];
  const auto& rotation=local_rotations[i];
  if(!finite_vec3(joint.bind_position)||!std::isfinite(rotation.pitch_degrees)||
     !std::isfinite(rotation.yaw_degrees)||!std::isfinite(rotation.roll_degrees)||
     std::abs(rotation.pitch_degrees)>3600.0||std::abs(rotation.yaw_degrees)>3600.0||
     std::abs(rotation.roll_degrees)>3600.0) return false;
  if(i==0U) { if(joint.parent!=-1) return false; }
  else if(joint.parent<0||static_cast<std::size_t>(joint.parent)>=i) return false;
 }
 std::vector<WorldJointTransform> candidate(count);
 const Quaternion root_rotation=quaternion_from_euler_degrees(
  root_motion.pitch_degrees,root_motion.yaw_degrees,root_motion.roll_degrees);
 for(std::size_t i=0;i<count;++i) {
  const Quaternion local=quaternion_from_euler_degrees(local_rotations[i].pitch_degrees,
   local_rotations[i].yaw_degrees,local_rotations[i].roll_degrees);
  if(i==0U) {
   candidate[i].position={rig.joints[i].bind_position.x+root_motion.translation.x,
    rig.joints[i].bind_position.y+root_motion.translation.y,
    rig.joints[i].bind_position.z+root_motion.translation.z};
   candidate[i].rotation=normalized(multiply(root_rotation,local));
  } else {
   const std::size_t parent=static_cast<std::size_t>(rig.joints[i].parent);
   const auto& parent_bind=rig.joints[parent].bind_position;
   const auto& child_bind=rig.joints[i].bind_position;
   const procgen::Vec3 offset{child_bind.x-parent_bind.x,child_bind.y-parent_bind.y,
                              child_bind.z-parent_bind.z};
   const auto world_offset=rotate(candidate[parent].rotation,offset);
   candidate[i].position={candidate[parent].position.x+world_offset.x,
    candidate[parent].position.y+world_offset.y,candidate[parent].position.z+world_offset.z};
   candidate[i].rotation=normalized(multiply(candidate[parent].rotation,local));
  }
  if(!finite_vec3(candidate[i].position)||!std::isfinite(candidate[i].rotation.x)||
     !std::isfinite(candidate[i].rotation.y)||!std::isfinite(candidate[i].rotation.z)||
     !std::isfinite(candidate[i].rotation.w)) return false;
 }
 output.swap(candidate);
 return true;
}
} // namespace mtbx::character
