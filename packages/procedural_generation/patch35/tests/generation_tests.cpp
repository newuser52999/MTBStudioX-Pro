#include "mtbx/procgen/generation.hpp"
#include <cmath>
#include <iostream>
using namespace mtbx::procgen;
int main() {
 TerrainSettings ts{}; ts.samples_x=32; ts.samples_z=24; ts.seed=42;
 const auto a=generate_terrain(ts); if(!a.status) return 1;
 const auto b=generate_terrain(ts); if(!b.status||a.terrain.heights!=b.terrain.heights) return 2;
 if(a.terrain.heights.size()!=768u||a.terrain.normals.size()!=768u) return 3;
 for(const auto& n:a.terrain.normals) {
  const double len=std::sqrt(n.x*n.x+n.y*n.y+n.z*n.z);
  if(!std::isfinite(len)||std::abs(len-1.0)>1e-9||n.y<=0.0) return 4;
 }
 ts.samples_x=1; if(generate_terrain(ts).status.error!=Error::InvalidDimensions) return 5;
 ts.samples_x=2048; ts.samples_z=2048;
 if(generate_terrain(ts).status.error!=Error::ResourceLimit) return 6;
 ts.samples_x=32; ts.samples_z=24; ts.frequency=0.0;
 if(generate_terrain(ts).status.error!=Error::InvalidNumber) return 7;
 ts.frequency=0.035; ts.octaves=13;
 if(generate_terrain(ts).status.error!=Error::InvalidOctaves) return 8;
 ts.octaves=5; ts.persistence=0.0;
 if(generate_terrain(ts).status.error!=Error::InvalidPersistence) return 9;
 ts.persistence=0.5; ts.seed=43;
 const auto c=generate_terrain(ts); if(!c.status||c.terrain.heights==a.terrain.heights) return 10;
 CharacterRecipe cr{}; const auto rig=generate_humanoid_rig(cr);
 if(!rig.status||rig.rig.joints.size()!=16u) return 11;
 for(std::size_t i=0;i<rig.rig.joints.size();++i) {
  const auto parent=rig.rig.joints[i].parent;
  if(parent>=static_cast<std::int32_t>(i)||parent< -1) return 12;
 }
 cr.height=0.1; if(generate_humanoid_rig(cr).status.error!=Error::InvalidCharacter) return 13;
 cr.height=1.8; cr.arm_length=std::nan("");
 if(generate_humanoid_rig(cr).status.error!=Error::InvalidCharacter) return 14;
 ScatterSettings ss{}; ss.requested_count=50; ss.seed=9; ss.min_spacing=1.5;
 const auto s1=generate_scatter(ss), s2=generate_scatter(ss);
 if(!s1.status||s1.placements.size()!=s2.placements.size()) return 15;
 if(s1.placements.size()!=s2.placements.size()) return 16;
 for(std::size_t i=0;i<s1.placements.size();++i) {
  if(s1.placements[i].stable_id!=s2.placements[i].stable_id||
     s1.placements[i].position.x!=s2.placements[i].position.x||
     s1.placements[i].position.z!=s2.placements[i].position.z) return 17;
  for(std::size_t j=i+1;j<s1.placements.size();++j) {
   const double dx=s1.placements[i].position.x-s1.placements[j].position.x;
   const double dz=s1.placements[i].position.z-s1.placements[j].position.z;
   if(dx*dx+dz*dz+1e-12<ss.min_spacing*ss.min_spacing) return 18;
  }
 }
 ss.min_spacing=-1.0; if(generate_scatter(ss).status.error!=Error::InvalidSpacing) return 19;
 ss.min_spacing=1.0; ss.max_x=ss.min_x;
 if(generate_scatter(ss).status.error!=Error::InvalidScatterBounds) return 20;
 ss.max_x=100.0; ss.requested_count=5000;
 if(generate_scatter(ss).status.error!=Error::ResourceLimit) return 21;
 std::cout<<"generation_tests: 21 checks passed\n"; return 0;
}
