#include "mtbx/character/terrain_leg_ik.hpp"
#include "mtbx/character/rig_chain_ik.hpp"
#include "generated_pose.hpp"
#include "limb_targets.hpp"
#include <array>
#include <utility>

namespace mtbx::character {
namespace {
using Vec=procgen::Vec3;
Quaternion inverse_unit(Quaternion q) { return {-q.x,-q.y,-q.z,q.w}; }

} // namespace

// Swing an existing joint orientation to point its bone along a new
// direction, retaining the twist of the animation about the bone.
bool detail::aim(Quaternion current,Vec from,Vec to,Quaternion& result) {
 const double a=ik_length(from),b=ik_length(to);
 if(!std::isfinite(a)||!std::isfinite(b)||a<=1.0e-8||b<=1.0e-8) return false;
 from={from.x/a,from.y/a,from.z/a};
 to={to.x/b,to.y/b,to.z/b};
 auto axis=ik_cross(from,to);
 double w=1.0+ik_dot(from,to);
 if(w<1.0e-14) {
  axis=ik_cross(from,std::abs(from.x)<0.8?Vec{1,0,0}:Vec{0,1,0});
  w=0.0;
 }
 result=normalized(multiply(normalized({axis.x,axis.y,axis.z,w}),current));
 return true;
}

namespace {
bool solve_limb(const procgen::CharacterRig& rig,const detail::LimbTarget& target,
 const std::vector<WorldJointTransform>& world,
 std::vector<LocalJointTransform>& local,std::vector<bool>& claimed) {
 if(target.tip>=world.size()) return false;
 // The generated-rig adapter already checked the full parent ordering.
 std::array<std::size_t,4> limb{};
 limb.back()=target.tip;
 for(std::size_t i=3;i>0;--i) {
  const auto parent=rig.joints[limb[i]].parent;
  if(parent<0) return false;
  limb[i-1]=static_cast<std::size_t>(parent);
 }
 for(const auto joint:limb) {
  if(claimed[joint]) return false;
  claimed[joint]=true;
 }
 const auto [base,middle,end,tip]=limb;
 const auto& tip_target=target.position;
 const auto offset=ik_sub(world[tip].position,world[end].position);
 const auto end_target=target.wrist?
  ik_sub(tip_target,rotate(*target.wrist,local[tip].translation)):
  ik_add_scaled(tip_target,target.up,ik_length(offset));

 RigChainIkInput chain;
 chain.joint_positions={world[base].position,world[middle].position,world[end].position};
 chain.middle_joint=1;
 chain.end_joint=2;
 chain.target=end_target;
 chain.pole=target.pole;
 chain.minimum_reach_epsilon=1.0e-8;
 const auto solved=solve_rig_chain_ik(chain);
 // Exact full extension is nudged inward by the numerical reach epsilon.
 if(!solved.success||solved.chain_solution.end_effector_error>2.0e-8) return false;
 const auto& points=solved.candidate_joint_positions;
 std::array<Quaternion,4> desired{};
 for(std::size_t i=0;i<2;++i) {
  const auto& joint=world[limb[i]];
  if(!detail::aim(joint.rotation,ik_sub(world[limb[i+1]].position,joint.position),
          ik_sub(points[i+1],points[i]),desired[i])) return false;
 }
 if(target.wrist) {
  desired[2]=*target.wrist;
  desired[3]=*target.wrist;
 } else if(!detail::aim(world[end].rotation,offset,ik_sub(tip_target,end_target),desired[2])||
    !detail::aim(world[tip].rotation,rotate(world[tip].rotation,{0,1,0}),target.up,desired[3]))
  return false;

 // Convert the world targets back to parent-relative rotations. Re-running
 // FK preserves bind lengths and propagates the edit to any fingers or toes.
 const auto parent=rig.joints[base].parent;
 Quaternion previous=parent<0?Quaternion{}:world[static_cast<std::size_t>(parent)].rotation;
 for(std::size_t i=0;i<limb.size();++i) {
  local[limb[i]].rotation=normalized(multiply(inverse_unit(previous),desired[i]));
  previous=desired[i];
 }
 return true;
}
} // namespace

bool evaluate_terrain_pose(const procgen::CharacterRig& rig,
 const std::vector<JointLocalRotation>& rotations,const SkeletonRootMotion& motion,
 const procgen::Terrain& terrain,std::span<const FootPlant> plants,CharacterPose& output) {
 std::vector<LocalJointTransform> local;
 if(plants.size()>2||!detail::build_local_pose(rig,rotations,motion,local)) return false;
 std::array<detail::LimbTarget,2> targets{};
 for(std::size_t i=0;i<plants.size();++i) {
  const auto& plant=plants[i];
  TerrainSurfaceSample surface;
  if(!std::isfinite(plant.pivot_to_sole)||plant.pivot_to_sole<0.0||
     !place_foot_on_terrain(terrain,plant.x,plant.z,plant.contact,surface)) return false;
  targets[i]={plant.foot_joint,plant.knee_pole,
              ik_add_scaled(surface.position,surface.normal,plant.pivot_to_sole),surface.normal};
 }
 return detail::solve_limb_targets(rig,local,std::span(targets).first(plants.size()),output);
}

bool detail::solve_limb_targets(const procgen::CharacterRig& rig,
 std::vector<LocalJointTransform>& local,std::span<const LimbTarget> targets,
 CharacterPose& output) {
 CharacterPose candidate;
 auto pose=evaluate_skeleton_pose(local);
 if(!pose.success) return false;
 const auto count=local.size();
 if(!targets.empty()) {
  std::vector<bool> claimed(count);
  for(const auto& target:targets)
   if(!solve_limb(rig,target,pose.world,local,claimed)) return false;
  pose=evaluate_skeleton_pose(local);
  if(!pose.success) return false;
 }
 candidate.world=std::move(pose.world);
 candidate.skinning.reserve(count);
 for(std::size_t i=0;i<count;++i) {
  const auto& joint=candidate.world[i];
  const auto& bind=rig.joints[i].bind_position;
  const auto& q=joint.rotation;
  const auto translation=ik_sub(joint.position,bind);
  if(!finite_vec3(translation)) return false;
  candidate.skinning.push_back({bind,translation,{q.x,q.y,q.z,q.w},joint.scale});
 }
 output=std::move(candidate);
 return true;
}
} // namespace mtbx::character
