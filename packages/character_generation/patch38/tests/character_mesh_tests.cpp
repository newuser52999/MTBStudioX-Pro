#include "mtbx/character/character_mesh.hpp"
#include <cmath>
#include <iostream>
#include <limits>
using namespace mtbx;
int main() {
 procgen::CharacterRecipe recipe{};
 const auto rig=procgen::generate_humanoid_rig(recipe);
 if(!rig.status||rig.rig.joints.size()!=16U) return 1;
 const auto mesh=character::generate_humanoid_mesh(recipe,rig.rig);
 if(!mesh.status) { std::cerr<<mesh.status.detail<<'\n'; return 2; }
 if(mesh.mesh.vertices.empty()||mesh.mesh.indices.empty()||mesh.mesh.joint_count!=16U) return 3;
 if(!character::validate_character_mesh(mesh.mesh)) return 24;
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
 const std::size_t vertices_per_joint=
  static_cast<std::size_t>(character::MeshSettings{}.latitude_rings+1U)*
  static_cast<std::size_t>(character::MeshSettings{}.longitude_segments+1U);
 for(std::size_t joint_index=0;joint_index<rig.rig.joints.size();++joint_index) {
  const auto& joint=rig.rig.joints[joint_index];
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
   const double gx=(vertex.position.x-joint.bind_position.x)/(rx*rx);
   const double gy=(vertex.position.y-joint.bind_position.y)/(ry*ry);
   const double gz=(vertex.position.z-joint.bind_position.z)/(rz*rz);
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
 const auto distant_mesh=character::generate_humanoid_mesh(recipe,distant_rig);
 if(!distant_mesh.status||!character::validate_skin_weights(distant_mesh.mesh)) return 18;
 for(const auto& vertex:distant_mesh.mesh.vertices) {
  double sum=0.0;
  for(std::size_t slot=0;slot<4U;++slot) sum+=vertex.skin.weights[slot];
  if(!std::isfinite(sum)||std::abs(sum-1.0)>1.0e-8) return 19;
 }
 procgen::CharacterRig extreme_separation{};
 extreme_separation.joints.push_back({"root",-1,{0.0,0.0,0.0}});
 extreme_separation.joints.push_back({"far_child",0,{1.0e200,0.0,0.0}});
 const auto underflow_mesh=character::generate_humanoid_mesh(recipe,extreme_separation);
 if(!underflow_mesh.status||!character::validate_skin_weights(underflow_mesh.mesh)) return 20;
 for(const auto& vertex:underflow_mesh.mesh.vertices) {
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

 const auto has_defect=[](const std::vector<character::MeshDiagnostic>& diagnostics,
                          character::MeshDefect defect) {
  for(const auto& item:diagnostics) if(item.defect==defect) return true;
  return false;
 };
 if(!character::inspect_character_mesh(mesh.mesh).empty()) return 31;
 if(!has_defect(character::inspect_character_mesh(character::CharacterMesh{}),
                character::MeshDefect::EmptyMesh)) return 32;
 auto diagnostic_bad=mesh.mesh;
 diagnostic_bad.indices[0]=UINT32_MAX;
 if(!has_defect(character::inspect_character_mesh(diagnostic_bad),
                character::MeshDefect::IndexOutOfRange)) return 33;
 diagnostic_bad=mesh.mesh;
 diagnostic_bad.vertices.front().u=2.0;
 if(!has_defect(character::inspect_character_mesh(diagnostic_bad),
                character::MeshDefect::InvalidUv)) return 34;
 diagnostic_bad=mesh.mesh;
 diagnostic_bad.vertices.front().skin.weights[0]=-0.25;
 if(!has_defect(character::inspect_character_mesh(diagnostic_bad),
                character::MeshDefect::InvalidSkinWeights)) return 35;
 diagnostic_bad=mesh.mesh;
 diagnostic_bad.indices[1]=diagnostic_bad.indices[0];
 diagnostic_bad.indices[2]=diagnostic_bad.indices[0];
 if(!has_defect(character::inspect_character_mesh(diagnostic_bad),
                character::MeshDefect::DegenerateTriangle)) return 36;
 diagnostic_bad=mesh.mesh;
 for(auto& vertex:diagnostic_bad.vertices) {
  vertex.normal.x=-vertex.normal.x;
  vertex.normal.y=-vertex.normal.y;
  vertex.normal.z=-vertex.normal.z;
 }
 if(!has_defect(character::inspect_character_mesh(diagnostic_bad),
                character::MeshDefect::InwardFacingTriangle)) return 37;
 diagnostic_bad=mesh.mesh;
 diagnostic_bad.bounds.minimum.x=diagnostic_bad.bounds.maximum.x+1.0;
 if(!has_defect(character::inspect_character_mesh(diagnostic_bad),
                character::MeshDefect::InvalidBounds)) return 38;

 auto normal_damage=mesh.mesh;
 const auto original_position=normal_damage.vertices.front().position;
 const auto original_uv=normal_damage.vertices.front().u;
 const auto original_skin=normal_damage.vertices.front().skin;
 for(auto& vertex:normal_damage.vertices)
  vertex.normal={std::numeric_limits<double>::quiet_NaN(),0.0,0.0};
 const auto repaired_normals=character::rebuild_vertex_normals(normal_damage);
 if(!repaired_normals.success||
    !character::validate_character_mesh(repaired_normals.repaired_mesh)) return 39;
 if(normal_damage.vertices.front().normal.x==repaired_normals.repaired_mesh.vertices.front().normal.x)
  return 40;
 if(normal_damage.vertices.front().position.x!=original_position.x||
    repaired_normals.repaired_mesh.vertices.front().position.x!=original_position.x||
    repaired_normals.repaired_mesh.vertices.front().u!=original_uv||
    repaired_normals.repaired_mesh.vertices.front().skin.weights!=original_skin.weights||
    repaired_normals.repaired_mesh.vertices.front().skin.joints!=original_skin.joints)
  return 41;
 auto unrepairable=mesh.mesh;
 unrepairable.indices[1]=unrepairable.indices[0];
 unrepairable.indices[2]=unrepairable.indices[0];
 const auto rejected_repair=character::rebuild_vertex_normals(unrepairable);
 if(rejected_repair.success||!rejected_repair.repaired_mesh.vertices.empty()) return 42;

 auto damaged_skin=mesh.mesh;
 const auto saved_indices=damaged_skin.indices;
 const auto saved_position=damaged_skin.vertices.front().position;
 const auto saved_normal=damaged_skin.vertices.front().normal;
 const auto saved_uv=damaged_skin.vertices.front().u;
 damaged_skin.vertices.front().skin.weights[0]=-0.5;
 damaged_skin.vertices.front().skin.joints[1]=UINT16_MAX;
 if(character::validate_skin_weights(damaged_skin)) return 43;
 const auto repaired_skin=character::rebuild_skin_weights(damaged_skin,rig.rig);
 if(!repaired_skin.success||
    !character::validate_character_mesh(repaired_skin.repaired_mesh)) return 44;
 if(character::validate_skin_weights(damaged_skin)) return 45;
 if(repaired_skin.repaired_mesh.indices!=saved_indices||
    repaired_skin.repaired_mesh.vertices.front().position.x!=saved_position.x||
    repaired_skin.repaired_mesh.vertices.front().position.y!=saved_position.y||
    repaired_skin.repaired_mesh.vertices.front().position.z!=saved_position.z||
    repaired_skin.repaired_mesh.vertices.front().normal.x!=saved_normal.x||
    repaired_skin.repaired_mesh.vertices.front().normal.y!=saved_normal.y||
    repaired_skin.repaired_mesh.vertices.front().normal.z!=saved_normal.z||
    repaired_skin.repaired_mesh.vertices.front().u!=saved_uv) return 46;
 for(const auto& vertex:repaired_skin.repaired_mesh.vertices) {
  double total=0.0;
  bool padding=false;
  for(std::size_t slot=0;slot<4U;++slot) {
   const auto weight=vertex.skin.weights[slot];
   if(weight==0.0) {
    padding=true;
    if(vertex.skin.joints[slot]!=0U) return 47;
   } else {
    if(padding||vertex.skin.joints[slot]>=rig.rig.joints.size()) return 48;
    total+=weight;
   }
  }
  if(!std::isfinite(total)||std::abs(total-1.0)>1.0e-8) return 49;
 }
 auto invalid_bind_rig=rig.rig;
 invalid_bind_rig.joints[1].name=invalid_bind_rig.joints[0].name;
 const auto rejected_skin=character::rebuild_skin_weights(damaged_skin,invalid_bind_rig);
 if(rejected_skin.success||!rejected_skin.repaired_mesh.vertices.empty()) return 50;
 auto invalid_geometry=damaged_skin;
 invalid_geometry.indices[0]=UINT32_MAX;
 const auto rejected_geometry=character::rebuild_skin_weights(invalid_geometry,rig.rig);
 if(rejected_geometry.success||!rejected_geometry.repaired_mesh.vertices.empty()) return 51;
 std::cout<<"character_mesh_tests: 30 checks passed\n"; return 0;
}
