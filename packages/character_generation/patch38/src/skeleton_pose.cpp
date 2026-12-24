#include "mtbx/character/skeleton_pose.hpp"
#include <cmath>

namespace mtbx::character {
namespace {
using Quat=std::array<double,4>;
using Vec=procgen::Vec3;
bool finite(double x) noexcept { return std::isfinite(x); }
bool finite_vec(const Vec& v) noexcept { return finite(v.x)&&finite(v.y)&&finite(v.z); }
double dot(const Quat& a,const Quat& b) noexcept {
 return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]+a[3]*b[3];
}
Quat multiply(const Quat& a,const Quat& b) noexcept {
 return {
  a[3]*b[0]+a[0]*b[3]+a[1]*b[2]-a[2]*b[1],
  a[3]*b[1]-a[0]*b[2]+a[1]*b[3]+a[2]*b[0],
  a[3]*b[2]+a[0]*b[1]-a[1]*b[0]+a[2]*b[3],
  a[3]*b[3]-a[0]*b[0]-a[1]*b[1]-a[2]*b[2]
 };
}
Vec rotate(const Quat& q,const Vec& v) noexcept {
 const Vec u{q[0],q[1],q[2]};
 const double uv=u.x*v.x+u.y*v.y+u.z*v.z;
 const double uu=u.x*u.x+u.y*u.y+u.z*u.z;
 const Vec c{u.y*v.z-u.z*v.y,u.z*v.x-u.x*v.z,u.x*v.y-u.y*v.x};
 return {2.0*uv*u.x+(q[3]*q[3]-uu)*v.x+2.0*q[3]*c.x,
         2.0*uv*u.y+(q[3]*q[3]-uu)*v.y+2.0*q[3]*c.y,
         2.0*uv*u.z+(q[3]*q[3]-uu)*v.z+2.0*q[3]*c.z};
}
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
  if(!finite_vec(local.translation)||!finite_vec(local.scale)||
     local.scale.x<=limits.minimum_scale||local.scale.y<=limits.minimum_scale||
     local.scale.z<=limits.minimum_scale) {
   result.world.clear();
   result.detail="Joint contains non-finite translation or non-positive/near-zero scale.";
   return result;
  }
  double norm=0.0;
  for(const double q:local.rotation) {
   if(!finite(q)) { norm=-1.0; break; }
   norm+=q*q;
  }
  if(norm<=0.0||!finite(norm)||std::abs(norm-1.0)>limits.quaternion_tolerance) {
   result.world.clear();
   result.detail="Joint rotation must be a finite unit quaternion.";
   return result;
  }
  WorldJointTransform world;
  if(local.parent_index<0) {
   world.position=local.translation;
   world.rotation=local.rotation;
   world.scale=local.scale;
   ++result.root_count;
  } else {
   const auto& parent=result.world[static_cast<std::size_t>(local.parent_index)];
   const Vec scaled{local.translation.x*parent.scale.x,
                    local.translation.y*parent.scale.y,
                    local.translation.z*parent.scale.z};
   world.position=add(parent.position,rotate(parent.rotation,scaled));
   world.rotation=multiply(parent.rotation,local.rotation);
   const double qnorm=std::sqrt(dot(world.rotation,world.rotation));
   if(!finite(qnorm)||qnorm<=0.0) {
    result.world.clear();
    result.detail="World quaternion composition failed.";
    return result;
   }
   for(auto& q:world.rotation) q/=qnorm;
   world.scale={parent.scale.x*local.scale.x,
                parent.scale.y*local.scale.y,
                parent.scale.z*local.scale.z};
  }
  if(!finite_vec(world.position)||!finite_vec(world.scale)||
     !finite(world.scale.x)||!finite(world.scale.y)||!finite(world.scale.z)) {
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
} // namespace mtbx::character
