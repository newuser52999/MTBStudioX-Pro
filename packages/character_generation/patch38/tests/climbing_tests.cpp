#include "mtbx/character/climbing.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <iostream>
#include <limits>

namespace {
using namespace mtbx::character;
namespace proc=mtbx::procgen;
#define CHECK(expr) do { if(!(expr)) { std::cerr<<__LINE__<<" "<<#expr<<"\n"; return false; } } while(false)
double distance(proc::Vec3 a,proc::Vec3 b) { return ik_length(ik_sub(a,b)); }

bool sequence(double scale,double height,double gap,double yaw) {
 proc::CharacterRecipe recipe{1.8*scale,.44*scale,.32*scale,.62*scale,.92*scale};
 const auto rig=proc::generate_humanoid_rig(recipe).rig;
 const auto mesh=generate_humanoid_mesh(recipe,rig).mesh;
 const double length=recipe.leg_length;
 const ClimbPath path{{3,0,3},yaw,gap*length,height*length};
 const auto forward=rotate(quaternion_from_euler_degrees(0,yaw,0),{0,0,1});
 const auto edge=ik_add_scaled(path.origin,forward,path.distance);
 const auto depth=[&](proc::Vec3 p){return ik_dot(ik_sub(p,edge),forward);};
 const proc::Terrain floor{2,2,8,8,{0,0,0,0},{}};
 ClimbFrame prev;
 for(int i=0;i<=120;++i) {
  ClimbFrame frame;
  CHECK(sample_climb(rig,path,i/120.0,frame));
  const auto& joints=frame.pose.world;
  CHECK(joints.size()==rig.joints.size());
  // Never release the last grip until a foot has landed above the lip.
  CHECK(frame.hands[0]==Support::Ledge||frame.hands[1]==Support::Ledge||
        frame.feet[0]==Support::Floor||frame.feet[1]==Support::Ledge);
  if(i==0||i==120) {
   const auto center=i==0?path.origin:ik_add_scaled(edge,forward,.44*length);
   LocomotionFrame idle;
   CHECK(sample_locomotion(rig,floor,{Gait::Idle,center.x,center.z,yaw},0,idle));
   for(std::size_t j=0;j<joints.size();++j) {
    auto p=idle.pose.world[j].position;
    if(i==120) p.y+=path.rise;
    CHECK(distance(p,joints[j].position)<1e-7);
   }
  }
  for(std::size_t j=1;j<joints.size();++j) {
   const auto parent=static_cast<std::size_t>(rig.joints[j].parent);
   const double bind=distance(rig.joints[j].bind_position,rig.joints[parent].bind_position);
   CHECK(std::abs(distance(joints[j].position,joints[parent].position)-bind)<1e-8);
   CHECK(depth(joints[j].position)<1e-8||joints[j].position.y>=path.rise-1e-8);
   if(i>0) CHECK(distance(joints[j].position,prev.pose.world[j].position)<.16*scale);
  }
  for(std::size_t side=0;side<2;++side) {
   const auto hand=9+4*side,foot=17+4*side;
   if(i>=26&&i<=78) CHECK(frame.hands[side]==Support::Ledge);
   if(i==(side==0?60:48)) CHECK(frame.feet[side]==Support::Wall);
   if(i==120) CHECK(frame.feet[side]==Support::Ledge);
   if(frame.feet[side]==Support::Wall)
    CHECK(std::abs(depth(joints[foot].position)+foot_radius_ratio*length)<1e-8);
   if(frame.hands[side]==Support::Ledge) {
    CHECK(depth(joints[hand].position)>0);
    CHECK(std::abs(joints[hand].position.y-path.rise-.08*length)<1e-8);
    if(prev.hands[side]==Support::Ledge)
     CHECK(distance(joints[hand].position,prev.pose.world[hand].position)<1e-8);
   }
   if(i&&frame.feet[side]!=Support::Free&&frame.feet[side]==prev.feet[side])
    CHECK(distance(joints[foot].position,prev.pose.world[foot].position)<1e-8);
  }
  if(i%3==0) {
   const auto skin=evaluate_character_deformation(mesh,frame.pose.skinning);
   CHECK(skin.valid);
   for(auto p:skin.positions) CHECK(p.y>=-1e-8&&(depth(p)<1e-8||p.y>=path.rise-1e-8));
  }
  prev=std::move(frame);
 }
 CHECK(prev.phase==ClimbPhase::Complete);
 auto bad=path;
 bad.rise=3*length;
 CHECK(!sample_climb(rig,bad,.2,prev));
 CHECK(!sample_climb(rig,path,std::numeric_limits<double>::quiet_NaN(),prev));
 auto broken=rig;
 broken.joints[9].parent=4;
 CHECK(!sample_climb(broken,path,.5,prev));
 CHECK(prev.phase==ClimbPhase::Complete);
 return true;
}
}
int main() {
 return sequence(1,1.05,.31,0)&&sequence(1,1.55,.56,180)&&
        sequence(1.15,1.32,.4,37)?0:1;
}
