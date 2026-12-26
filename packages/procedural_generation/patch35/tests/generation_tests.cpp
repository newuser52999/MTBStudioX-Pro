#include "mtbx/procgen/generation.hpp"
#include <array>
#include <cmath>
#include <string>
#include <iostream>
#include <limits>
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
 if(!rig.status||rig.rig.joints.size()!=52u) return 11;
 const auto joint_index=[&rig](const char* name) {
  for(std::size_t i=0;i<rig.rig.joints.size();++i)
   if(rig.rig.joints[i].name==name) return static_cast<std::int32_t>(i);
  return static_cast<std::int32_t>(-1);
 };
 const auto left_hip=joint_index("left_hip"),left_knee=joint_index("left_knee");
 const auto left_ankle=joint_index("left_ankle"),left_foot=joint_index("left_foot");
 const auto right_hip=joint_index("right_hip"),right_knee=joint_index("right_knee");
 const auto right_ankle=joint_index("right_ankle"),right_foot=joint_index("right_foot");
 if(left_hip<0||left_knee<0||left_ankle<0||left_foot<0||
    right_hip<0||right_knee<0||right_ankle<0||right_foot<0) return 34;
 if(rig.rig.joints[static_cast<std::size_t>(left_knee)].parent!=left_hip||
    rig.rig.joints[static_cast<std::size_t>(left_ankle)].parent!=left_knee||
    rig.rig.joints[static_cast<std::size_t>(left_foot)].parent!=left_ankle||
    rig.rig.joints[static_cast<std::size_t>(right_knee)].parent!=right_hip||
    rig.rig.joints[static_cast<std::size_t>(right_ankle)].parent!=right_knee||
    rig.rig.joints[static_cast<std::size_t>(right_foot)].parent!=right_ankle) return 35;
 const auto left_wrist=joint_index("left_wrist"),left_hand=joint_index("left_hand");
 const auto right_wrist=joint_index("right_wrist"),right_hand=joint_index("right_hand");
 if(left_wrist<0||left_hand<0||right_wrist<0||right_hand<0) return 36;
 if(rig.rig.joints[static_cast<std::size_t>(left_wrist)].parent!=joint_index("left_elbow")||
    rig.rig.joints[static_cast<std::size_t>(left_hand)].parent!=left_wrist||
    rig.rig.joints[static_cast<std::size_t>(right_wrist)].parent!=joint_index("right_elbow")||
    rig.rig.joints[static_cast<std::size_t>(right_hand)].parent!=right_wrist) return 37;
 const std::array<const char*,5> finger_names{{"thumb","index","middle","ring","little"}};
 for(const char* side:{"left","right"}) {
  const auto palm=joint_index(side[0]=='l'?"left_hand":"right_hand");
  for(const char* finger:finger_names) {
   std::int32_t parent=palm;
   for(int segment=1;segment<=3;++segment) {
    const std::string name=std::string(side)+"_"+finger+"_"+std::to_string(segment);
    const auto index=joint_index(name.c_str());
    if(index<0||rig.rig.joints[static_cast<std::size_t>(index)].parent!=parent) return 38;
    parent=index;
   }
  }
 }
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
 // Finite inputs are not sufficient to guarantee representable intermediates.
 const double huge=std::numeric_limits<double>::max();
 const double tiny=std::numeric_limits<double>::denorm_min();
 const auto rejected=[](const TerrainResult& r) {
  return r.status.error==Error::InvalidNumber&&r.terrain.heights.empty()&&
         r.terrain.normals.empty()&&r.terrain.samples_x==0U&&r.terrain.samples_z==0U;
 };
 ts=TerrainSettings{}; ts.samples_x=4; ts.samples_z=4; ts.frequency=huge;
 if(!rejected(generate_terrain(ts))) return 22;
 ts.frequency=0x1p51; ts.octaves=3;
 if(!rejected(generate_terrain(ts))) return 23;
 ts.frequency=0.035; ts.octaves=5; ts.amplitude=huge; ts.persistence=1.0;
 if(!rejected(generate_terrain(ts))) return 24;
 ts.amplitude=12.0; ts.persistence=0.5; ts.size_x=tiny;
 if(!rejected(generate_terrain(ts))) return 25;
 ts.size_x=1e-200; ts.size_z=1e-200;
 const auto steep=generate_terrain(ts);
 if(!steep.status) return 26;
 for(const auto& n:steep.terrain.normals) {
  if(!std::isfinite(n.x)||!std::isfinite(n.y)||!std::isfinite(n.z)||
     n.y<=0.0||std::abs(std::hypot(n.x,n.y,n.z)-1.0)>1e-12) return 27;
 }
 ss=ScatterSettings{}; ss.requested_count=8; ss.min_x=-huge; ss.max_x=huge;
 ss.min_z=-huge; ss.max_z=huge; ss.min_spacing=huge;
 const auto wide=generate_scatter(ss);
 if(!wide.status||wide.placements.empty()) return 28;
 for(std::size_t i=0;i<wide.placements.size();++i) {
  const auto& p=wide.placements[i].position;
  if(!std::isfinite(p.x)||!std::isfinite(p.z)||p.x<ss.min_x||p.x>ss.max_x||
     p.z<ss.min_z||p.z>ss.max_z) return 29;
  for(std::size_t j=0;j<i;++j) {
   const auto& q=wide.placements[j].position;
   if(std::hypot(p.x-q.x,p.z-q.z)<ss.min_spacing) return 30;
  }
 }
 ss.min_x=0.0; ss.max_x=1e-200; ss.min_z=0.0; ss.max_z=1e-200;
 ss.min_spacing=2e-200;
 const auto narrow=generate_scatter(ss);
 if(!narrow.status||narrow.placements.size()!=1U) return 31;
 ss.min_x=1.0; ss.max_x=std::nextafter(1.0,2.0);
 ss.min_z=1.0; ss.max_z=std::nextafter(1.0,2.0); ss.min_spacing=tiny;
 const auto rounded=generate_scatter(ss);
 if(!rounded.status||rounded.placements.empty()||rounded.placements.size()>4U) return 32;
 for(std::size_t i=0;i<rounded.placements.size();++i)
  for(std::size_t j=0;j<i;++j)
   if(rounded.placements[i].position.x==rounded.placements[j].position.x&&
      rounded.placements[i].position.z==rounded.placements[j].position.z) return 33;
 std::cout<<"generation_tests: 38 numbered checks passed\n"; return 0;
}
