#include "mtbx/procgen/generation.hpp"
#include <cmath>
#include <iostream>
using namespace mtbx::procgen;
int main() {
 TerrainSettings s{}; s.samples_x=9; s.samples_z=7; s.seed=99;
 const auto generated=generate_terrain(s); if(!generated.status) return 1;
 const auto mesh=build_terrain_mesh(generated.terrain); if(!mesh.status) return 2;
 if(mesh.mesh.vertices.size()!=63u||mesh.mesh.indices.size()!=8u*6u*6u) return 3;
 if(mesh.mesh.bounds.minimum.x!=0.0||mesh.mesh.bounds.maximum.x!=s.size_x||
    mesh.mesh.bounds.minimum.z!=0.0||mesh.mesh.bounds.maximum.z!=s.size_z) return 4;
 if(mesh.mesh.vertices.front().u!=0.0||mesh.mesh.vertices.front().v!=0.0||
    mesh.mesh.vertices.back().u!=1.0||mesh.mesh.vertices.back().v!=1.0) return 5;
 for(const auto& v:mesh.mesh.vertices) {
  const double len=std::sqrt(v.normal.x*v.normal.x+v.normal.y*v.normal.y+v.normal.z*v.normal.z);
  if(!std::isfinite(len)||std::abs(len-1.0)>1e-8) return 6;
  if(v.position.x<0.0||v.position.x>s.size_x||v.position.z<0.0||v.position.z>s.size_z) return 7;
 }
 for(const auto index:mesh.mesh.indices) if(index>=mesh.mesh.vertices.size()) return 8;
 Terrain invalid{}; if(build_terrain_mesh(invalid).status.error!=Error::InvalidDimensions) return 9;
 invalid.samples_x=2; invalid.samples_z=2; invalid.size_x=1; invalid.size_z=1;
 if(build_terrain_mesh(invalid).status.error!=Error::InvalidDimensions) return 10;
 invalid.heights={0,0,0,0}; invalid.normals={{0,1,0},{0,1,0},{0,1,0},{0,1,0}};
 invalid.heights[2]=std::nan("");
 if(build_terrain_mesh(invalid).status.error!=Error::InvalidNumber) return 11;
 invalid.heights[2]=0; invalid.size_x=0;
 if(build_terrain_mesh(invalid).status.error!=Error::InvalidNumber) return 12;
 invalid.size_x=1; invalid.normals.pop_back();
 if(build_terrain_mesh(invalid).status.error!=Error::InvalidDimensions) return 13;
 std::cout<<"terrain_mesh_tests: 13 checks passed\n"; return 0;
}
