#include "mtbx/character/character_rig_pose_ik.hpp"
#include <algorithm>
#include <cmath>

namespace mtbx::character {
namespace {
using Vec=procgen::Vec3;
bool finite_vec(const Vec& v) noexcept {
 return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);
}
Vec sub(const Vec& a,const Vec& b) noexcept { return {a.x-b.x,a.y-b.y,a.z-b.z}; }
Vec cross(const Vec& a,const Vec& b) noexcept {
 return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x};
}
double dot(const Vec& a,const Vec& b) noexcept { return a.x*b.x+a.y*b.y+a.z*b.z; }
double length(const Vec& v) noexcept { return std::hypot(v.x,v.y,v.z); }
Quaternion multiply_q(const Quaternion& a,const Quaternion& b) noexcept {
 return normalized(multiply(a,b));
}
Quaternion swing_between(const Vec& from,const Vec& to,bool& ok) noexcept {
 const double from_length=length(from),to_length=length(to);
 if(!std::isfinite(from_length)||!std::isfinite(to_length)||
    from_length<=1.0e-10||to_length<=1.0e-10) {
  ok=false; return {};
 }
 const Vec a{from.x/from_length,from.y/from_length,from.z/from_length};
 const Vec b{to.x/to_length,to.y/to_length,to.z/to_length};
 const double cosine=std::clamp(dot(a,b),-1.0,1.0);
 if(cosine>1.0-1.0e-12) { ok=true; return {}; }
 if(cosine< -1.0+1.0e-10) {
  const Vec axis_hint=std::abs(a.x)<0.8?Vec{1.0,0.0,0.0}:Vec{0.0,1.0,0.0};
  Vec axis=cross(a,axis_hint);
  const double axis_length=length(axis);
  if(!std::isfinite(axis_length)||axis_length<=1.0e-10) {
   ok=false; return {};
  }
  axis={axis.x/axis_length,axis.y/axis_length,axis.z/axis_length};
  ok=true; return {axis.x,axis.y,axis.z,0.0};
 }
 const Vec axis=cross(a,b);
 Quaternion q{axis.x,axis.y,axis.z,1.0+cosine};
 q=normalized(q);
 const double qn=q.x*q.x+q.y*q.y+q.z*q.z+q.w*q.w;
 ok=std::isfinite(qn)&&qn>0.999999;
 return q;
}
}
CharacterRigPoseIkResult solve_character_rig_pose_ik(
 const procgen::CharacterRig& rig,
 const std::vector<JointLocalRotation>& local_rotations,
 const SkeletonRootMotion& root_motion,
 std::size_t root_joint,std::size_t middle_joint,std::size_t end_joint,
 const Vec& target,const Vec& pole) {
 CharacterRigPoseIkResult result;
 const auto count=rig.joints.size();
 if(root_joint>=count||middle_joint>=count||end_joint>=count||
    root_joint==middle_joint||root_joint==end_joint||middle_joint==end_joint||
    rig.joints[middle_joint].parent!=static_cast<std::int32_t>(root_joint)||
    rig.joints[end_joint].parent!=static_cast<std::int32_t>(middle_joint)||
    !finite_vec(target)||!finite_vec(pole)) {
  result.detail="IK joints must be a direct root-middle-end CharacterRig chain with finite target and pole.";
  return result;
 }
 std::vector<WorldJointTransform> world;
 if(!evaluate_skeleton_pose(rig,local_rotations,root_motion,world)) {
  result.detail="CharacterRig forward-kinematics evaluation failed.";
  return result;
 }
 const Vec upper_vector=sub(world[middle_joint].position,world[root_joint].position);
 const Vec lower_vector=sub(world[end_joint].position,world[middle_joint].position);
 const double upper_length=length(upper_vector),lower_length=length(lower_vector);
 if(!std::isfinite(upper_length)||!std::isfinite(lower_length)||
    upper_length<=1.0e-8||lower_length<=1.0e-8) {
  result.detail="CharacterRig limb has a degenerate world-space segment.";
  return result;
 }
 TwoBoneIkInput input;
 input.root=world[root_joint].position;
 input.target=target;
 input.pole=pole;
 input.upper_length=upper_length;
 input.lower_length=lower_length;
 TwoBoneIkSolution solution;
 if(!solve_two_bone_ik(input,solution)) {
  result.detail="Two-bone IK solver rejected the CharacterRig chain.";
  return result;
 }
 bool upper_ok=false,lower_ok=false;
 const Quaternion upper_swing=swing_between(
    upper_vector,sub(solution.middle,solution.root),upper_ok);
 const Quaternion lower_swing=swing_between(
    lower_vector,sub(solution.end,solution.middle),lower_ok);
 if(!upper_ok||!lower_ok) {
  result.detail="Could not construct finite world-space swing rotations for the solved limb.";
  return result;
 }
 result.candidate_world_pose=world;
 result.candidate_world_pose[root_joint].rotation=
    multiply_q(upper_swing,world[root_joint].rotation);
 result.candidate_world_pose[middle_joint].rotation=
    multiply_q(lower_swing,world[middle_joint].rotation);
 result.candidate_world_pose[middle_joint].position=solution.middle;
 result.candidate_world_pose[end_joint].position=solution.end;
 result.chain_solution=solution;
 for(const auto& joint:result.candidate_world_pose) {
  if(!finite_vec(joint.position)||
     !std::isfinite(joint.rotation.x)||!std::isfinite(joint.rotation.y)||
     !std::isfinite(joint.rotation.z)||!std::isfinite(joint.rotation.w)) {
   result.candidate_world_pose.clear();
   result.detail="IK candidate contains non-finite world transforms.";
   return result;
  }
 }
 result.success=true;
 result.detail=solution.target_clamped
  ?"CharacterRig IK candidate generated at the nearest reachable target; local pose is unchanged."
  :"CharacterRig IK candidate generated from evaluated hierarchy; local pose is unchanged.";
 return result;
}
} // namespace mtbx::character
