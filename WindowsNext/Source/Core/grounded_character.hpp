#pragma once
#include "character_skeleton.hpp"
#include "mtbx/character/skeletal_pose.hpp"
#include "mtbx/character/terrain_foot_contact.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <limits>

namespace mtb::characters {
namespace grounding {
using mtbx::procgen::Vec3;
using mtbx::character::Quaternion;

// Both generated leg segments point down in bind space.
inline Quaternion leg_rotation(Vec3 segment) {
 const double horizontal=std::hypot(segment.x,segment.z);
 if(horizontal==0.0) return segment.y>0.0 ? Quaternion{1,0,0,0} : Quaternion{};
 const double half=0.5*std::atan2(horizontal,-segment.y);
 const double sine=std::sin(half);
 return {-segment.z/horizontal*sine,0,segment.x/horizontal*sine,std::cos(half)};
}
}

// Convert one animation frame to WindowsNext local bones. The root is in
// terrain coordinates. Preserve the animated ankle orientation and foot offset.
// Reject unreachable contacts instead of saving a floating or stretched foot.
inline bool grounded_character_pose(const mtbx::procgen::CharacterRecipe& recipe,
 const std::vector<mtbx::character::JointLocalRotation>& frame,
 const mtbx::character::SkeletonRootMotion& motion,const mtbx::procgen::Terrain& terrain,
 const mtbx::character::FootContactSettings& settings,Skeleton& output) {
 namespace pose=mtbx::character;
 const auto generated=mtbx::procgen::generate_humanoid_rig(recipe);
 const auto& rig=generated.rig;
 std::vector<pose::WorldJointTransform> world;
 if(!generated.status||!pose::evaluate_skeleton_pose(rig,frame,motion,world)) return false;
 const auto forward=pose::rotate(world.front().rotation,{0,0,1});
 for(const std::string side:{"left_","right_"}) {
  const auto find=[&](const std::string& name) {
   for(std::size_t i=0;i<rig.joints.size();++i)
    if(rig.joints[i].name==name) return i;
   return rig.joints.size();
  };
  const auto hip=find(side+"hip"),knee=find(side+"knee");
  const auto ankle=find(side+"ankle"),foot=find(side+"foot");
  if(hip>=world.size()||knee>=world.size()||ankle>=world.size()||foot>=world.size()) return false;
  const auto sole=world[foot].position;
  pose::TerrainSurfaceSample contact;
  if(!pose::place_foot_on_terrain(terrain,sole.x,sole.z,settings,contact)) return false;
  const auto offset=pose::ik_sub(sole,world[ankle].position);
  const auto root=world[hip].position;
  pose::TwoBoneIkInput input{root,pose::ik_sub(contact.position,offset),
   pose::ik_add_scaled(root,forward,1.0),
   pose::ik_length(pose::ik_sub(world[knee].position,root)),
   pose::ik_length(pose::ik_sub(world[ankle].position,world[knee].position))};
  pose::TwoBoneIkSolution solution;
  if(!pose::solve_two_bone_ik(input,solution)||
     pose::ik_length(pose::ik_sub(solution.end,input.target))>1.0e-7) return false;
  world[hip].rotation=grounding::leg_rotation(pose::ik_sub(solution.middle,root));
  world[knee].rotation=grounding::leg_rotation(pose::ik_sub(solution.end,solution.middle));
 }

 std::vector<Bone> bones;
 bones.reserve(world.size());
 for(std::size_t i=0;i<world.size();++i) {
  const auto& joint=rig.joints[i];
  auto translation=world[i].position;
  auto rotation=world[i].rotation;
  if(i!=0U) {
   const auto parent=static_cast<std::size_t>(joint.parent);
   translation=pose::ik_sub(joint.bind_position,rig.joints[parent].bind_position);
   const auto q=world[parent].rotation;
   rotation=pose::normalized(pose::multiply({-q.x,-q.y,-q.z,q.w},rotation));
  }
  if(std::max({std::abs(translation.x),std::abs(translation.y),std::abs(translation.z)})>
     (std::numeric_limits<float>::max)()) return false;
  bones.push_back({joint.name,joint.parent,
   {static_cast<float>(translation.x),static_cast<float>(translation.y),static_cast<float>(translation.z)},
   {static_cast<float>(rotation.x),static_cast<float>(rotation.y),
    static_cast<float>(rotation.z),static_cast<float>(rotation.w)},{1,1,1}});
 }
 return output.assign(std::move(bones));
}
} // namespace mtb::characters
