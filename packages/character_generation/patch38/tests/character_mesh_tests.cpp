#include "mtbx/character/character_mesh.hpp"
#include <cmath>
#include <iostream>
using namespace mtbx;
int main() {
 procgen::CharacterRecipe recipe{};
 const auto rig=procgen::generate_humanoid_rig(recipe);
 if(!rig.status||rig.rig.joints.size()!=16U) return 1;
 const auto mesh=character::generate_humanoid_mesh(recipe,rig.rig);
 if(!mesh.status) { std::cerr<<mesh.status.detail<<'\n'; return 2; }
 if(mesh.mesh.vertices.empty()||mesh.mesh.indices.empty()||mesh.mesh.joint_count!=16U) return 3;
 if(mesh.mesh.indices.size()%3U!=0U||!character::validate_skin_weights(mesh.mesh)) return 4;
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
 std::cout<<"character_mesh_tests: 10 checks passed\n"; return 0;
}
