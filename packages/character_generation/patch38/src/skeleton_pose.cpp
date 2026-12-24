#include "generated_pose.hpp"
#include <cmath>

namespace mtbx::character {
namespace {
using Vec=procgen::Vec3;
bool finite(double x) noexcept { return std::isfinite(x); }
Vec add(const Vec& a,const Vec& b) noexcept { return {a.x+b.x,a.y+b.y,a.z+b.z}; }
}
SkeletonPoseResult evaluate_skeleton_pose(
 const std::vector<LocalJointTransform>& joints,const SkeletonPoseLimits& limits) {
 SkeletonPoseResult result;
 if(joints.empty()||joints.size()>limits.max_joints||
    !finite(limits.quaternion_tolerance)||limits.quaternion_tolerance<0.0||
    !finite(limits.minimum_scale)||limits.minimum_scale<=0.0) {
  result.detail="Skeleton is empty, exceeds the joint cap or has invalid evaluation limits.";
  return result;
 }
 result.world.reserve(joints.size());
 for(std::size_t i=0;i<joints.size();++i) {
  const auto& local=joints[i];
  if(local.parent_index < -1 ||
     (local.parent_index>=0&&static_cast<std::size_t>(local.parent_index)>=i)) {
   result.world.clear();
   result.detail="Joint hierarchy must be acyclic and ordered parent-before-child.";
   return result;
  }
  if(!finite_vec3(local.translation)||!finite_vec3(local.scale)||
     local.scale.x<=limits.minimum_scale||local.scale.y<=limits.minimum_scale||
     local.scale.z<=limits.minimum_scale) {
   result.world.clear();
   result.detail="Joint contains non-finite translation or non-positive/near-zero scale.";
   return result;
  }
  const auto& q=local.rotation;
  const double norm=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
  if(norm<=0.0||!finite(norm)||std::abs(norm-1.0)>limits.quaternion_tolerance) {
   result.world.clear();
   result.detail="Joint rotation must be a finite unit quaternion.";
   return result;
  }
  WorldJointTransform world;
  if(local.parent_index<0) {
   world.position=local.translation;
   world.rotation=normalized(local.rotation);
   world.scale=local.scale;
   ++result.root_count;
  } else {
   const auto& parent=result.world[static_cast<std::size_t>(local.parent_index)];
   const Vec scaled{local.translation.x*parent.scale.x,
                    local.translation.y*parent.scale.y,
                    local.translation.z*parent.scale.z};
   world.position=add(parent.position,rotate(parent.rotation,scaled));
   world.rotation=normalized(multiply(parent.rotation,normalized(local.rotation)));
   world.scale={parent.scale.x*local.scale.x,
                parent.scale.y*local.scale.y,
                parent.scale.z*local.scale.z};
  }
  if(!finite_vec3(world.position)||!finite_vec3(world.scale)||
     world.scale.x<=0.0||world.scale.y<=0.0||world.scale.z<=0.0) {
   result.world.clear();
   result.detail="Forward kinematics produced non-finite world transforms.";
   return result;
  }
  result.world.push_back(world);
 }
 result.success=true;
 result.detail="Forward kinematics evaluated all joints in parent-before-child order.";
 return result;
}
bool detail::build_local_pose(const procgen::CharacterRig& rig,
 const std::vector<JointLocalRotation>& local_rotations,
 const SkeletonRootMotion& root_motion,
 std::vector<LocalJointTransform>& local) {
 const std::size_t count=rig.joints.size();
 if(count==0U||count>SkeletonPoseLimits{}.max_joints||local_rotations.size()!=count||!finite_vec3(root_motion.translation)||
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
 local.resize(count);
 const Quaternion root_rotation=quaternion_from_euler_degrees(
  root_motion.pitch_degrees,root_motion.yaw_degrees,root_motion.roll_degrees);
 for(std::size_t i=0;i<count;++i) {
  const auto& joint=rig.joints[i];
  const auto& r=local_rotations[i];
  local[i].parent_index=joint.parent;
  local[i].rotation=quaternion_from_euler_degrees(r.pitch_degrees,r.yaw_degrees,r.roll_degrees);
  if(i==0U) {
   local[i].translation=add(joint.bind_position,root_motion.translation);
   local[i].rotation=multiply(root_rotation,local[i].rotation);
  } else {
   const auto& parent=rig.joints[static_cast<std::size_t>(joint.parent)].bind_position;
   local[i].translation={joint.bind_position.x-parent.x,joint.bind_position.y-parent.y,
                         joint.bind_position.z-parent.z};
  }
 }
 return true;
}

bool evaluate_skeleton_pose(const procgen::CharacterRig& rig,
 const std::vector<JointLocalRotation>& local_rotations,
 const SkeletonRootMotion& root_motion,
 std::vector<WorldJointTransform>& output) {
 std::vector<LocalJointTransform> local;
 if(!detail::build_local_pose(rig,local_rotations,root_motion,local)) return false;
 auto pose=evaluate_skeleton_pose(local);
 if(!pose.success) return false;
 output.swap(pose.world);
 return true;
}
} // namespace mtbx::character
