#include "mtbx/character/character_mesh.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <string>
#include <utility>
#include <type_traits>
using namespace mtbx;
int main() {
 procgen::CharacterRecipe recipe{};
 const auto rig=procgen::generate_humanoid_rig(recipe);
 if(!rig.status||rig.rig.joints.size()!=52U) return 1;
 const auto mesh=character::generate_humanoid_mesh(recipe,rig.rig);
 if(!mesh.status) { std::cerr<<mesh.status.detail<<'\n'; return 2; }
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
 std::cout<<"character_mesh_repair_tests passed\n"; return 0;
}
