#include "mtbx/character/terrain_leg_ik.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <array>
#include <iostream>
#include <limits>

using namespace mtbx;
using namespace mtbx::character;

int main() {
 const procgen::CharacterRecipe recipe{};
 const auto generated=procgen::generate_humanoid_rig(recipe);
 const auto& rig=generated.rig;
 if(!generated.status) return 1;
 const auto index=[&](const char* name) {
  for(std::size_t i=0;i<rig.joints.size();++i)
   if(rig.joints[i].name==name) return i;
  return rig.joints.size();
 };
 const auto left=index("left_foot"),right=index("right_foot"),hand=index("left_hand");
 if(left>=rig.joints.size()||right>=rig.joints.size()||hand>=rig.joints.size()) return 2;
 std::vector<JointLocalRotation> rotations(rig.joints.size());
 rotations[hand].yaw_degrees=12;
 SkeletonRootMotion motion{};
 const double radius=recipe.leg_length*0.12;
 motion.translation={1,radius+0.02,1};
 procgen::Terrain terrain{2,2,2,2,{0,0.04,0,0.04},{}};
 std::array<FootPlant,2> feet{{
  {left,0.84,1.0,{0.84,0.5,2},radius,{}},
  {right,1.16,1.0,{1.16,0.5,2},radius,{}}
 }};
 CharacterPose rest,solved;
 if(!evaluate_terrain_pose(rig,rotations,motion,terrain,{},rest)||
    !evaluate_terrain_pose(rig,rotations,motion,terrain,feet,solved)) return 3;
 if(solved.skinning.size()!=rig.joints.size()||solved.world.size()!=rig.joints.size()) return 4;
 for(const auto& plant:feet) {
  const auto& foot=solved.world[plant.foot_joint];
  const auto up=rotate(foot.rotation,{0,1,0});
  const auto sole=ik_add_scaled(foot.position,up,-radius);
  if(std::abs(sole.y-(0.02*plant.x+0.02))>1.0e-8||std::abs(sole.x-plant.x)>1.0e-8||
     std::abs(sole.z-plant.z)>1.0e-8||std::abs(up.x/up.y+0.02)>1.0e-9) return 5;
 }
 if(solved.world[index("left_knee")].position.z<=1.0||
    solved.world[index("right_knee")].position.z<=1.0) return 6;
 for(std::size_t i=1;i<rig.joints.size();++i) {
  const auto parent=static_cast<std::size_t>(rig.joints[i].parent);
  const double bind=ik_length(ik_sub(rig.joints[i].bind_position,rig.joints[parent].bind_position));
  const double posed=ik_length(ik_sub(solved.world[i].position,solved.world[parent].position));
  if(std::abs(bind-posed)>1.0e-9) return 7;
 }
 if(ik_length(ik_sub(solved.world[hand].position,rest.world[hand].position))>1.0e-9||
    std::abs(solved.world[hand].rotation.w-rest.world[hand].rotation.w)>1.0e-9) return 8;
 const auto mesh=generate_humanoid_mesh(recipe,rig);
 if(!mesh.status) return 9;
 const auto deformed=evaluate_character_deformation(mesh.mesh,solved.skinning);
 if(!deformed.valid||deformed.positions.size()!=mesh.mesh.vertices.size()) {
  for(const auto& f:deformed.findings) std::cerr<<f.element_index<<" "<<f.detail<<'\n';
  return 10;
 }
 // Verify the rendered sole too. Correct joint positions alone cannot
 // catch the root dragging a planted vertex through the terrain.
 const MeshSettings settings{};
 const auto stride=settings.longitude_segments+1U;
 for(const auto& plant:feet) {
  const auto sole_index=(plant.foot_joint*(settings.latitude_rings+1U)+settings.latitude_rings)*stride;
  const auto& actual=deformed.positions.at(sole_index);
  if(std::abs(actual.y-(0.02*plant.x+0.02))>1.0e-8||
     std::abs(actual.x-plant.x)>1.0e-8||std::abs(actual.z-plant.z)>1.0e-8) return 18;
 }
 const auto saved=solved.world[left].position;
 auto invalid=feet;
 invalid[1].x=1.99;
 if(evaluate_terrain_pose(rig,rotations,motion,terrain,invalid,solved)||
    solved.world[left].position.y!=saved.y) return 11;
 invalid=feet;
 invalid[1].contact.maximum_slope_degrees=1;
 if(evaluate_terrain_pose(rig,rotations,motion,terrain,invalid,solved)) return 12;
 invalid[1]=invalid[0];
 if(evaluate_terrain_pose(rig,rotations,motion,terrain,invalid,solved)) return 13;
 invalid=feet;
 invalid[0].knee_pole.x=std::numeric_limits<double>::quiet_NaN();
 if(evaluate_terrain_pose(rig,rotations,motion,terrain,invalid,solved)) return 14;
 invalid=feet;
 invalid[0].foot_joint=0;
 if(evaluate_terrain_pose(rig,rotations,motion,terrain,invalid,solved)) return 15;
 // Release the other leg and verify a yawed, animated stance.
 motion.yaw_degrees=90;
 rotations[index("left_hip")].pitch_degrees=10;
 feet[0].x=1.0;
 feet[0].z=1.16;
 feet[0].knee_pole={2,0.5,1.16};
 if(!evaluate_terrain_pose(rig,rotations,motion,terrain,std::span(feet).first(1),solved)||
    !evaluate_terrain_pose(rig,rotations,motion,terrain,{},rest)) return 16;
 if(ik_length(ik_sub(solved.world[right].position,rest.world[right].position))>1.0e-9||
    solved.world[index("left_knee")].position.x<=1.0) return 17;
 return 0;
}
