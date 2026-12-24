#include "mtbx/character/character_mesh.hpp"
#include "mtbx/character/hand_pose.hpp"
#include "mtbx/character/hand_pose_binding.hpp"
#include "mtbx/character/skeletal_pose.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include "mtbx/character/terrain_foot_contact.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <string>
#include <utility>
#include <type_traits>
using namespace mtbx;
static_assert(std::is_same_v<decltype(character::TwoBoneIkSolution{}.end),procgen::Vec3>, "IK endpoint must use mtbx::procgen::Vec3");
int main() {
 procgen::CharacterRecipe recipe{};
 const auto rig=procgen::generate_humanoid_rig(recipe);
 if(!rig.status||rig.rig.joints.size()!=52U) return 1;
 const auto mesh=character::generate_humanoid_mesh(recipe,rig.rig);
 if(!mesh.status) { std::cerr<<mesh.status.detail<<'\n'; return 2; }
 const character::MeshSettings default_mesh_settings{};
 const std::size_t vertices_per_joint=
  static_cast<std::size_t>(default_mesh_settings.latitude_rings+1U)*
  static_cast<std::size_t>(default_mesh_settings.longitude_segments+1U);
 const std::size_t equator_vertex=
  static_cast<std::size_t>(default_mesh_settings.latitude_rings/2U)*
  static_cast<std::size_t>(default_mesh_settings.longitude_segments+1U);
 for(const char* side:{"left","right"}) {
  for(const char* finger:{"thumb","index","middle","ring","little"}) {
   const std::string joint_name=std::string(side)+"_"+finger+"_1";
   std::size_t index=rig.rig.joints.size();
   for(std::size_t i=0;i<rig.rig.joints.size();++i)
    if(rig.rig.joints[i].name==joint_name) { index=i; break; }
   if(index>=rig.rig.joints.size()) return 34;
   const double expected_radius=recipe.arm_length*
    (std::string(finger)=="thumb"?0.03:0.025);
   const auto& vertex=mesh.mesh.vertices[index*vertices_per_joint+equator_vertex];
   const double actual_radius=vertex.position.x-rig.rig.joints[index].bind_position.x;
   if(std::abs(actual_radius-expected_radius)>1.0e-9) return 35;
  }
 }
 auto collapsed_rig=rig.rig;
 collapsed_rig.joints[1].bind_position=collapsed_rig.joints[0].bind_position;
 if(character::generate_humanoid_mesh(recipe,collapsed_rig).status.error!=character::Error::InvalidSkeleton) return 32;
 collapsed_rig=rig.rig;
 collapsed_rig.joints[1].bind_position.x=1.0e-9;
 collapsed_rig.joints[1].bind_position.y=0.0;
 collapsed_rig.joints[1].bind_position.z=0.0;
 if(character::generate_humanoid_mesh(recipe,collapsed_rig).status.error!=character::Error::InvalidSkeleton) return 33;
 if(mesh.mesh.vertices.empty()||mesh.mesh.indices.empty()||mesh.mesh.joint_count!=52U) return 3;
 if(!character::validate_character_mesh(mesh.mesh)) return 24;
 auto inward_face=mesh.mesh;
 std::swap(inward_face.indices[1],inward_face.indices[2]);
 if(character::validate_character_mesh(inward_face)) return 31;
 const double nan=std::numeric_limits<double>::quiet_NaN();
 auto bad_position=mesh.mesh; bad_position.vertices.front().position.x=nan;
 if(character::validate_character_mesh(bad_position)) return 25;
 auto bad_normal=mesh.mesh; bad_normal.vertices.front().normal.y=nan;
 if(character::validate_character_mesh(bad_normal)) return 26;
 auto bad_uv=mesh.mesh; bad_uv.vertices.front().u=1.5;
 if(character::validate_character_mesh(bad_uv)) return 27;
 auto bad_bounds=mesh.mesh; bad_bounds.bounds.minimum.x=bad_bounds.bounds.maximum.x+1.0;
 if(character::validate_character_mesh(bad_bounds)) return 28;
 if(mesh.mesh.indices.size()%3U!=0U||!character::validate_skin_weights(mesh.mesh)) return 4;
 for(std::size_t tri=0;tri<mesh.mesh.indices.size();tri+=3U) {
  const auto& a=mesh.mesh.vertices[mesh.mesh.indices[tri]];
  const auto& b=mesh.mesh.vertices[mesh.mesh.indices[tri+1U]];
  const auto& c=mesh.mesh.vertices[mesh.mesh.indices[tri+2U]];
  const double abx=b.position.x-a.position.x,aby=b.position.y-a.position.y,abz=b.position.z-a.position.z;
  const double acx=c.position.x-a.position.x,acy=c.position.y-a.position.y,acz=c.position.z-a.position.z;
  const double nx=aby*acz-abz*acy,ny=abz*acx-abx*acz,nz=abx*acy-aby*acx;
  const double area2=nx*nx+ny*ny+nz*nz;
  if(area2<=1.0e-20) return 29;
  const double sx=a.normal.x+b.normal.x+c.normal.x;
  const double sy=a.normal.y+b.normal.y+c.normal.y;
  const double sz=a.normal.z+b.normal.z+c.normal.z;
  if(nx*sx+ny*sy+nz*sz<=0.0) return 15;
 }
 const std::size_t expected_triangles=
  static_cast<std::size_t>(rig.rig.joints.size())*
  (static_cast<std::size_t>(character::MeshSettings{}.latitude_rings)*
   character::MeshSettings{}.longitude_segments*2U-
   static_cast<std::size_t>(character::MeshSettings{}.longitude_segments)*2U);
 if(mesh.mesh.indices.size()!=expected_triangles*3U) return 30;
 for(std::size_t joint_index=0;joint_index<rig.rig.joints.size();++joint_index) {
  const auto& joint=rig.rig.joints[joint_index];
  auto center=joint.bind_position;
  if(joint.name=="root") {
   center.y=(rig.rig.joints[1].bind_position.y+rig.rig.joints[2].bind_position.y)*0.5;
  }
  double radius=recipe.height*0.07;
  const auto& name=joint.name;
  if(name=="pelvis") radius=recipe.hip_width*0.52;
  else if(name=="spine"||name=="chest") radius=recipe.shoulder_width*0.48;
  else if(name=="head") radius=recipe.height*0.105;
  else if(name.find("shoulder")!=std::string::npos) radius=recipe.shoulder_width*0.20;
  else if(name.find("elbow")!=std::string::npos) radius=recipe.arm_length*0.105;
  else if(name.find("hand")!=std::string::npos) radius=recipe.arm_length*0.095;
  else if(name.find("hip")!=std::string::npos) radius=recipe.hip_width*0.23;
  else if(name.find("foot")!=std::string::npos) radius=recipe.leg_length*0.12;
  else if(name=="neck") radius=recipe.height*0.045;
  const double rx=radius;
  const double ry=(name=="head"||name=="chest"||name=="pelvis")?radius*1.25:radius;
  const double rz=radius*0.78;
  for(std::size_t local=0;local<vertices_per_joint;++local) {
   const auto& vertex=mesh.mesh.vertices[joint_index*vertices_per_joint+local];
   const double gx=(vertex.position.x-center.x)/(rx*rx);
   const double gy=(vertex.position.y-center.y)/(ry*ry);
   const double gz=(vertex.position.z-center.z)/(rz*rz);
   const double gl=std::sqrt(gx*gx+gy*gy+gz*gz);
   if(!std::isfinite(gl)||gl<=0.0) return 16;
   const double alignment=(vertex.normal.x*gx+vertex.normal.y*gy+vertex.normal.z*gz)/gl;
   if(alignment<1.0-1.0e-8) return 17;
  }
 }
 for(const auto& v:mesh.mesh.vertices) {
  const double n=std::sqrt(v.normal.x*v.normal.x+v.normal.y*v.normal.y+v.normal.z*v.normal.z);
  if(!std::isfinite(n)||std::abs(n-1.0)>1.0e-8) return 5;
  if(v.u<0.0||v.u>1.0||v.v<0.0||v.v>1.0) return 6;
 }
 auto low=character::MeshSettings{}; low.max_vertices=10U;
 if(character::generate_humanoid_mesh(recipe,rig.rig,low).status.error!=character::Error::ResourceLimit) return 7;
 auto invalid=recipe; invalid.height=0.0;
 if(character::generate_humanoid_mesh(invalid,rig.rig).status.error!=character::Error::InvalidRecipe) return 8;
 auto broken=rig.rig; broken.joints[2].parent=99;
 if(character::generate_humanoid_mesh(recipe,broken).status.error!=character::Error::InvalidSkeleton) return 9;
 auto resolution=character::MeshSettings{}; resolution.latitude_rings=1;
 if(character::generate_humanoid_mesh(recipe,rig.rig,resolution).status.error!=character::Error::InvalidResolution) return 10;
 auto duplicate=mesh.mesh;
 duplicate.vertices.front().skin.joints[1]=duplicate.vertices.front().skin.joints[0];
 if(character::validate_skin_weights(duplicate)) return 11;
 for(const std::size_t joint_count:{2U,3U}) {
  procgen::CharacterRig small{};
  small.joints.push_back({"root",-1,{0.0,0.0,0.0}});
  small.joints.push_back({"child_a",0,{0.0,0.5,0.0}});
  if(joint_count==3U) small.joints.push_back({"child_b",0,{0.0,1.0,0.0}});
  const auto small_mesh=character::generate_humanoid_mesh(recipe,small);
  if(!small_mesh.status||!character::validate_skin_weights(small_mesh.mesh)) return 12;
  for(const auto& vertex:small_mesh.mesh.vertices) {
   for(std::size_t slot=0;slot<joint_count;++slot)
    if(vertex.skin.weights[slot]<=0.0||vertex.skin.joints[slot]>=joint_count) return 13;
   for(std::size_t slot=joint_count;slot<4U;++slot)
    if(vertex.skin.weights[slot]!=0.0||vertex.skin.joints[slot]!=0U) return 14;
  }
 }
 auto distant_rig=rig.rig;
 for(std::size_t i=0;i<distant_rig.joints.size();++i)
  distant_rig.joints[i].bind_position={static_cast<double>(i)*1.0e155,1.0e155,0.0};
 // At 1e155, adding a limb radius rounds back to the same coordinate.
 // Reject collapsed geometry, then test weight calculation on intact triangles.
 if(character::generate_humanoid_mesh(recipe,distant_rig).status.error!=
    character::Error::NonFiniteGeometry) return 80;
 for(const auto& joint:distant_rig.joints) {
  auto point=joint.bind_position;
  point.z=1.0e154;
  character::SkinInfluence skin{};
  if(!character::compute_skin_weights(point,distant_rig,skin)) return 18;
  double sum=0.0;
  for(std::size_t slot=0;slot<4U;++slot) {
   if(skin.weights[slot]<=0.0||skin.joints[slot]>=distant_rig.joints.size()) return 19;
   sum+=skin.weights[slot];
  }
  if(!std::isfinite(sum)||std::abs(sum-1.0)>1.0e-8) return 19;
 }
 const auto distant_mesh=character::rebuild_skin_weights(mesh.mesh,distant_rig);
 if(!distant_mesh.success||!character::validate_skin_weights(distant_mesh.repaired_mesh)) return 18;
 for(const auto& vertex:distant_mesh.repaired_mesh.vertices) {
  double sum=0.0;
  for(std::size_t slot=0;slot<4U;++slot) sum+=vertex.skin.weights[slot];
  if(!std::isfinite(sum)||std::abs(sum-1.0)>1.0e-8) return 19;
 }
 procgen::CharacterRig extreme_separation{};
 extreme_separation.joints.push_back({"root",-1,{0.0,0.0,0.0}});
 extreme_separation.joints.push_back({"far_child",0,{1.0e200,0.0,0.0}});
 auto local_rig=extreme_separation;
 local_rig.joints[1].bind_position.x=1.0;
 const auto local_mesh=character::generate_humanoid_mesh(recipe,local_rig);
 if(!local_mesh.status) return 81;
 const auto underflow_mesh=character::rebuild_skin_weights(local_mesh.mesh,extreme_separation);
 if(!underflow_mesh.success||!character::validate_skin_weights(underflow_mesh.repaired_mesh)) return 20;
 for(const auto& vertex:underflow_mesh.repaired_mesh.vertices) {
  bool padding=false;
  double sum=0.0;
  for(std::size_t slot=0;slot<4U;++slot) {
   if(vertex.skin.weights[slot]==0.0) {
    padding=true;
    if(vertex.skin.joints[slot]!=0U) return 21;
   } else {
    if(padding) return 22;
    sum+=vertex.skin.weights[slot];
   }
  }
  if(std::abs(sum-1.0)>1.0e-8) return 23;
 }
 const auto neutral=character::make_hand_pose(character::HandPosePreset::Neutral);
 const auto relaxed=character::make_hand_pose(character::HandPosePreset::Relaxed);
 const auto fist=character::make_hand_pose(character::HandPosePreset::Fist);
 const auto grip=character::make_hand_pose(character::HandPosePreset::Grip);
 const auto point=character::make_hand_pose(character::HandPosePreset::Point);
 const auto pinch=character::make_hand_pose(character::HandPosePreset::Pinch);
 if(!character::valid_hand_pose(neutral)||!character::valid_hand_pose(relaxed)||
    !character::valid_hand_pose(fist)||!character::valid_hand_pose(grip)||
    !character::valid_hand_pose(point)||!character::valid_hand_pose(pinch)) return 36;
 const auto finger_index=static_cast<std::size_t>(character::Finger::Index);
 if(point.fingers[finger_index].flexion_degrees[0]!=0.0||
    fist.fingers[finger_index].flexion_degrees[1]<=relaxed.fingers[finger_index].flexion_degrees[1]||
    pinch.thumb_opposition_degrees<=grip.thumb_opposition_degrees) return 37;
 character::HandPose blended{};
 if(!character::blend_hand_pose(neutral,fist,0.5,blended)||
    std::abs(blended.fingers[finger_index].flexion_degrees[1]-
     fist.fingers[finger_index].flexion_degrees[1]*0.5)>1.0e-9) return 38;
 if(character::blend_hand_pose(neutral,fist,1.5,blended)) return 39;
 auto invalid_pose=grip;
 invalid_pose.fingers[finger_index].flexion_degrees[0]=std::numeric_limits<double>::quiet_NaN();
 if(character::valid_hand_pose(invalid_pose)) return 40;
 invalid_pose=grip; invalid_pose.wrist_pitch_degrees=91.0;
 if(character::valid_hand_pose(invalid_pose)) return 41;
 std::vector<character::JointLocalRotation> left_rotations,right_rotations;
 auto grip_pose=grip;
 grip_pose.wrist_pitch_degrees=15.0;
 if(!character::bind_hand_pose(rig.rig,character::HandSide::Left,grip_pose,left_rotations)||
    !character::bind_hand_pose(rig.rig,character::HandSide::Right,grip_pose,right_rotations)||
    left_rotations.size()!=rig.rig.joints.size()||right_rotations.size()!=rig.rig.joints.size()) return 42;
 const auto joint_index=[&rig](const std::string& name) {
  for(std::size_t i=0;i<rig.rig.joints.size();++i)
   if(rig.rig.joints[i].name==name) return i;
  return rig.rig.joints.size();
 };
 const auto left_wrist=joint_index("left_wrist"),right_wrist=joint_index("right_wrist");
 const auto left_thumb=joint_index("left_thumb_1"),right_thumb=joint_index("right_thumb_1");
 const auto left_index=joint_index("left_index_2"),right_index=joint_index("right_index_2");
 if(left_rotations[left_wrist].pitch_degrees!=15.0||
    right_rotations[right_wrist].pitch_degrees!=15.0||
    left_rotations[left_thumb].yaw_degrees!=-grip_pose.thumb_opposition_degrees||
    right_rotations[right_thumb].yaw_degrees!=grip_pose.thumb_opposition_degrees||
    left_rotations[left_index].pitch_degrees!=grip_pose.fingers[finger_index].flexion_degrees[1]||
    right_rotations[right_index].pitch_degrees!=grip_pose.fingers[finger_index].flexion_degrees[1]) return 43;
 auto incomplete_rig=rig.rig;
 incomplete_rig.joints.erase(incomplete_rig.joints.begin()+static_cast<std::ptrdiff_t>(left_index));
 std::vector<character::JointLocalRotation> unchanged(1);
 unchanged[0].pitch_degrees=7.0;
 if(character::bind_hand_pose(incomplete_rig,character::HandSide::Left,grip_pose,unchanged)||
    unchanged.size()!=1U||unchanged[0].pitch_degrees!=7.0) return 44;
 invalid_pose=grip_pose;
 invalid_pose.fingers[finger_index].flexion_degrees[1]=std::numeric_limits<double>::infinity();
 if(character::bind_hand_pose(rig.rig,character::HandSide::Right,invalid_pose,right_rotations)) return 45;
 auto duplicate_rig=rig.rig;
 duplicate_rig.joints.push_back(duplicate_rig.joints[joint_index("left_index_1")]);
 if(character::bind_hand_pose(duplicate_rig,character::HandSide::Left,grip_pose,unchanged)||
    unchanged.size()!=1U||unchanged[0].pitch_degrees!=7.0) return 46;
 auto malformed_rig=rig.rig;
 malformed_rig.joints[joint_index("left_wrist")].parent=-1;
 if(character::bind_hand_pose(malformed_rig,character::HandSide::Left,grip_pose,unchanged)||
    unchanged.size()!=1U||unchanged[0].pitch_degrees!=7.0) return 47;
 if(character::bind_hand_pose(rig.rig,static_cast<character::HandSide>(2),grip_pose,unchanged)||
    unchanged.size()!=1U||unchanged[0].pitch_degrees!=7.0) return 48;
 std::vector<character::JointLocalRotation> neutral_rotations(rig.rig.joints.size());
 std::vector<character::WorldJointTransform> world_pose;
 character::SkeletonRootMotion root_motion{};
 root_motion.translation={2.0,3.0,4.0};
 if(!character::evaluate_skeleton_pose(rig.rig,neutral_rotations,root_motion,world_pose)||
    world_pose.size()!=rig.rig.joints.size()) return 49;
 if(world_pose[0].position.x!=2.0||world_pose[0].position.y!=3.0||
    world_pose[0].position.z!=4.0) return 50;
 const auto pelvis_index=joint_index("pelvis");
 if(std::abs(world_pose[pelvis_index].position.y-
    (rig.rig.joints[pelvis_index].bind_position.y+3.0))>1.0e-9) return 51;
 root_motion={}; root_motion.roll_degrees=90.0;
 if(!character::evaluate_skeleton_pose(rig.rig,neutral_rotations,root_motion,world_pose)) return 52;
 const auto rotated_pelvis=world_pose[pelvis_index].position;
 if(std::abs(rotated_pelvis.x+rig.rig.joints[pelvis_index].bind_position.y)>1.0e-8||
    std::abs(rotated_pelvis.y)>1.0e-8) return 53;
 auto wrong_size=neutral_rotations; wrong_size.pop_back();
 std::vector<character::WorldJointTransform> preserved(1);
 preserved[0].position.x=9.0;
 if(character::evaluate_skeleton_pose(rig.rig,wrong_size,root_motion,preserved)||
    preserved.size()!=1U||preserved[0].position.x!=9.0) return 54;
 auto invalid_hierarchy=rig.rig;
 invalid_hierarchy.joints[2].parent=2;
 if(character::evaluate_skeleton_pose(invalid_hierarchy,neutral_rotations,root_motion,preserved)||
    preserved.size()!=1U||preserved[0].position.x!=9.0) return 55;
 auto invalid_rotation=neutral_rotations;
 invalid_rotation[4].yaw_degrees=std::numeric_limits<double>::quiet_NaN();
 if(character::evaluate_skeleton_pose(rig.rig,invalid_rotation,root_motion,preserved)||
    preserved.size()!=1U||preserved[0].position.x!=9.0) return 56;
 auto hand_pose_rotations=neutral_rotations;
 if(!character::bind_hand_pose(rig.rig,character::HandSide::Right,grip_pose,hand_pose_rotations)||
    !character::evaluate_skeleton_pose(rig.rig,hand_pose_rotations,root_motion,world_pose)) return 57;
 const auto right_thumb_joint=joint_index("right_thumb_1");
 if(std::abs(world_pose[right_thumb_joint].rotation.w-1.0)<1.0e-6) return 58;
 if(std::abs(character::ik_length({1.0e200,1.0e200,0.0})-
    std::hypot(1.0e200,1.0e200))>1.0e185) return 76;
 character::TwoBoneIkInput huge_pole{};
 huge_pole.root={0.0,0.0,0.0}; huge_pole.target={1.0,1.0,1.0};
 huge_pole.pole={1.0e308,1.0e308,1.0e308};
 huge_pole.upper_length=1.0; huge_pole.lower_length=1.0;
 character::TwoBoneIkSolution huge_pole_solution{};
 if(!character::solve_two_bone_ik(huge_pole,huge_pole_solution)||
    !character::finite_ik_vec3(huge_pole_solution.middle)) return 77;
 character::TwoBoneIkInput ik_input{};
 ik_input.root={0.0,0.0,0.0}; ik_input.target={1.0,1.0,0.0};
 ik_input.pole={0.0,0.0,2.0}; ik_input.upper_length=1.0; ik_input.lower_length=1.0;
 character::TwoBoneIkSolution ik_solution{};
 if(!character::solve_two_bone_ik(ik_input,ik_solution)) return 59;
 const auto upper_error=std::abs(character::ik_length(character::ik_sub(
  ik_solution.middle,ik_input.root))-1.0);
 const auto lower_error=std::abs(character::ik_length(character::ik_sub(
  ik_solution.end,ik_solution.middle))-1.0);
 if(upper_error>1.0e-6||lower_error>1.0e-6) return 60;
 if(ik_solution.middle.z<=0.0) return 61;
 ik_input.target={10.0,0.0,0.0};
 if(!character::solve_two_bone_ik(ik_input,ik_solution)||
    !ik_solution.target_clamped||ik_solution.solved_distance>=2.0) return 62;
 ik_input.target={0.0,0.0,0.0};
 if(!character::solve_two_bone_ik(ik_input,ik_solution)||
    !ik_solution.target_clamped||!character::finite_ik_vec3(ik_solution.middle)) return 63;
 ik_input.target={1.0,0.0,0.0}; ik_input.pole={2.0,0.0,0.0};
 if(!character::solve_two_bone_ik(ik_input,ik_solution)||
    !character::finite_ik_vec3(ik_solution.middle)) return 64;
 character::TwoBoneIkSolution preserved_ik{};
 preserved_ik.middle.x=17.0;
 ik_input.upper_length=0.0;
 if(character::solve_two_bone_ik(ik_input,preserved_ik)||
    preserved_ik.middle.x!=17.0) return 65;
 ik_input.upper_length=1.0;
 ik_input.target.x=std::numeric_limits<double>::quiet_NaN();
 if(character::solve_two_bone_ik(ik_input,preserved_ik)||
    preserved_ik.middle.x!=17.0) return 66;
 procgen::Terrain foot_terrain{};
 foot_terrain.samples_x=2U; foot_terrain.samples_z=2U;
 foot_terrain.size_x=1.0; foot_terrain.size_z=1.0;
 foot_terrain.heights={0.0,1.0,0.0,1.0};
 character::TerrainSurfaceSample surface{};
 if(!character::sample_terrain_surface(foot_terrain,0.5,0.5,surface)) return 67;
 if(std::abs(surface.position.y-0.5)>1.0e-9||
    std::abs(surface.slope_degrees-45.0)>1.0e-8||
    std::abs(surface.normal.y-std::sqrt(0.5))>1.0e-8) return 68;
 character::FootContactSettings contact{};
 contact.sole_clearance=0.1; contact.maximum_slope_degrees=50.0;
 if(!character::place_foot_on_terrain(foot_terrain,0.5,0.5,contact,surface)||
    std::abs(surface.position.y-0.6)>1.0e-9) return 69;
 contact.maximum_slope_degrees=30.0;
 surface.position.y=77.0;
 if(character::place_foot_on_terrain(foot_terrain,0.5,0.5,contact,surface)||
    surface.position.y!=77.0) return 70;
 if(character::sample_terrain_surface(foot_terrain,-0.1,0.5,surface)) return 71;
 auto malformed_terrain=foot_terrain;
 malformed_terrain.heights.pop_back();
 if(character::sample_terrain_surface(malformed_terrain,0.5,0.5,surface)) return 72;
 malformed_terrain=foot_terrain;
 malformed_terrain.heights[0]=std::numeric_limits<double>::quiet_NaN();
 if(character::sample_terrain_surface(malformed_terrain,0.1,0.1,surface)) return 73;
 contact.maximum_slope_degrees=90.0;
 if(character::place_foot_on_terrain(foot_terrain,0.5,0.5,contact,surface)) return 74;
 procgen::Terrain flat_terrain{};
 flat_terrain.samples_x=3U; flat_terrain.samples_z=3U;
 flat_terrain.size_x=2.0; flat_terrain.size_z=2.0;
 flat_terrain.heights.assign(9U,2.0);
 contact.maximum_slope_degrees=1.0;
 if(!character::place_foot_on_terrain(flat_terrain,2.0,2.0,contact,surface)||
    std::abs(surface.position.y-2.1)>1.0e-9||
    std::abs(surface.normal.y-1.0)>1.0e-9) return 75;
 procgen::Terrain steep_finite_terrain{};
 steep_finite_terrain.samples_x=2U; steep_finite_terrain.samples_z=2U;
 steep_finite_terrain.size_x=1.0; steep_finite_terrain.size_z=1.0;
 steep_finite_terrain.heights={0.0,1.0e200,0.0,1.0e200};
 if(!character::sample_terrain_surface(steep_finite_terrain,0.5,0.5,surface)||
    !std::isfinite(surface.normal.x)||!std::isfinite(surface.normal.y)||
    !std::isfinite(surface.slope_degrees)||surface.normal.y<=0.0) return 78;
 procgen::Terrain large_height_terrain{};
 large_height_terrain.samples_x=2U; large_height_terrain.samples_z=2U;
 large_height_terrain.size_x=1.0; large_height_terrain.size_z=1.0;
 large_height_terrain.heights={1.0e308,1.0e308,1.0e308,1.0e308};
 if(!character::sample_terrain_surface(large_height_terrain,0.5,0.5,surface)||
    surface.position.y!=1.0e308||std::abs(surface.normal.y-1.0)>1.0e-12) return 79;
 std::cout<<"character_mesh_tests passed\n"; return 0;
}
