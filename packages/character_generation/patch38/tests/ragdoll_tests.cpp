#include "mtbx/character/ragdoll.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <iostream>
#include <limits>

namespace {
using namespace mtbx::character;
namespace proc=mtbx::procgen;
#define CHECK(expr) do { if(!(expr)) { std::cerr<<__LINE__<<" "<<#expr<<"\n"; return false; } } while(false)
double distance(proc::Vec3 a,proc::Vec3 b) { return ik_length(ik_sub(a,b)); }
bool fall(bool wall,bool moving) {
 const auto rig=proc::generate_humanoid_rig({}).rig;
 const auto mesh=generate_humanoid_mesh({},rig).mesh;
 std::vector<Solid3D> world{{1,{0,-.25,0},{15,.25,15}}};
 if(wall) world.push_back({2,{0,1,1.6},{3,2,.1}});
 if(moving) world[0].displacement={.006,0,-.004};
 CharacterBody body;
 body.feet.y=wall?1.:0.;
 LocomotionFrame initial;
 CHECK(sample_body_gait(rig,body,Gait::Idle,0,0,initial));
 Ragdoll rag;
 CHECK(!rag.advance(world)&&!rag.recover(world,0));
 CHECK(rag.start(rig,initial.pose,{.25,0,wall?2.:0.}));
 CHECK(!rag.impact(0,{})&&!rag.impact(300,{})&&
       !rag.impact(4,{std::numeric_limits<double>::infinity(),0,0}));
 CHECK(rag.impact(3,{1,1,8}));
 CHECK(!rag.recover(world,0));
 auto repeat=rag;
 const auto step=[&]() {
  CHECK(rag.advance(world));
  for(auto& box:world) box.center=ik_add_scaled(box.center,box.displacement,1);
  const auto& pose=rag.pose();
  CHECK(pose.world.size()==rig.joints.size());
  CHECK(distance(pose.world[1].position,pose.world[5].position)>.58);
  for(std::size_t j=1;j<rig.joints.size();++j) {
   const auto parent=static_cast<std::size_t>(rig.joints[j].parent);
   const auto p=pose.world[j].position;
   CHECK(finite_vec3(p));
   const auto length=distance(rig.joints[j].bind_position,rig.joints[parent].bind_position);
   CHECK(std::abs(distance(p,pose.world[parent].position)-length)<1e-7);
  }
  return true;
 };
 unsigned frames=0;
 while(rag.state()==RagdollState::Falling&&frames<360) {
  CHECK(repeat.advance(world)&&step());
  CHECK(distance(repeat.pose().world[5].position,rag.pose().world[5].position)<1e-9);
  if(frames%4==0) {
   const auto skin=evaluate_character_deformation(mesh,rag.pose().skinning);
   CHECK(skin.valid);
   for(auto v:skin.positions) CHECK(v.y>=-1e-6&&(!wall||v.z<=1.50001));
  }
  ++frames;
 }
 CHECK(rag.state()==RagdollState::Resting&&frames>15);
 CHECK(rag.pose().world[5].position.y<.6);
 CHECK(repeat.impact(1,{0,3,0})&&repeat.state()==RagdollState::Falling);
 const auto previous=rag.pose().world[1].position;
 world.push_back({9,{previous.x,1.45,previous.z},{2,.04,2}});
 CHECK(!rag.recover(world,0)&&rag.state()==RagdollState::Resting);
 world.pop_back();
 CHECK(rag.recover(world,0)&&rag.state()==RagdollState::Recovering);
 const auto start=rag.body().feet;
 for(unsigned i=0;i<Ragdoll::recovery_ticks;++i) {
  const auto before=rag.pose().world[1].position;
  if(i==15) {
   CHECK(!rag.advance({}));
   CHECK(distance(rag.pose().world[1].position,before)==0);
  }
  CHECK(step());
  CHECK(distance(rag.pose().world[1].position,before)<.14);
  if(i%3==0) CHECK(evaluate_character_deformation(mesh,rag.pose().skinning).valid);
 }
 CHECK(rag.state()==RagdollState::Recovered&&!rag.advance(world));
 body=rag.body();
 CHECK(body.support==1&&distance(body.feet,ik_add_scaled(start,world[0].displacement,60))<1e-7);
 LocomotionFrame idle;
 CHECK(sample_body_gait(rig,body,Gait::Idle,0,0,idle));
 for(std::size_t j=0;j<rig.joints.size();++j)
  CHECK(distance(idle.pose.world[j].position,rag.pose().world[j].position)<1e-6);
 Contacts3D hit;
 constexpr std::array<GaitSegment,1> walk{{{Gait::Walk,2}}};
 LocomotionFrame first;
 CHECK(sample_body_gait(rig,body,Gait::Idle,walk,0,physics_step,first));
 CHECK(first.forward_speed>0&&first.forward_speed<.01);
 for(std::size_t j=0;j<rig.joints.size();++j)
  CHECK(distance(first.pose.world[j].position,rag.pose().world[j].position)<.01);
 body.velocity.x=1;
 CHECK(advance_character_3d(world,body,hit)&&body.support==1);
 return true;
}
}
int main() { return fall(false,false)&&fall(true,false)&&fall(false,true)?0:1; }
