#include "mtbx/procgen/generation.hpp"
#include <cmath>
#include <iostream>
#include <limits>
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
 Terrain extreme{}; extreme.samples_x=4; extreme.samples_z=3;
 extreme.size_x=std::numeric_limits<double>::max(); extreme.size_z=extreme.size_x;
 extreme.heights.assign(12,0.0); extreme.normals.assign(12,{0,1,0});
 const auto wide=build_terrain_mesh(extreme);
 if(!wide.status||wide.mesh.vertices.size()!=12u) return 14;
 for(const auto& v:wide.mesh.vertices) {
  if(!std::isfinite(v.position.x)||!std::isfinite(v.position.z)||
     v.position.x<0.0||v.position.x>extreme.size_x||v.position.z<0.0||v.position.z>extreme.size_z) return 15;
 }
 if(wide.mesh.vertices.back().position.x!=extreme.size_x||wide.mesh.vertices.back().position.z!=extreme.size_z) return 16;
 for(std::size_t i=1;i<4;++i) if(wide.mesh.vertices[i].position.x<=wide.mesh.vertices[i-1].position.x) return 17;
 extreme.size_x=std::numeric_limits<double>::denorm_min();
 const auto collapsed=build_terrain_mesh(extreme);
 if(collapsed.status.error!=Error::InvalidNumber||!collapsed.mesh.vertices.empty()||!collapsed.mesh.indices.empty()) return 18;
 extreme.size_x=1.0; extreme.size_z=std::numeric_limits<double>::denorm_min();
 const auto collapsed_z=build_terrain_mesh(extreme);
 if(collapsed_z.status.error!=Error::InvalidNumber||!collapsed_z.mesh.vertices.empty()||!collapsed_z.mesh.indices.empty()) return 19;
 extreme.size_z=1.0; extreme.size_x=std::numeric_limits<double>::min();
 if(!build_terrain_mesh(extreme).status) return 20;
 std::cout<<"terrain_mesh_tests: 20 checks passed\n"; return 0;
}
