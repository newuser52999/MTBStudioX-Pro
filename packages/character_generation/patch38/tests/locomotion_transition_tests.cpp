#include "mtbx/character/locomotion.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <utility>

namespace {
using namespace mtbx::character;
namespace proc=mtbx::procgen;

#define CHECK(expr) do { if(!(expr)) { std::cerr<<__LINE__<<": " #expr " failed\n"; return false; } } while(false)

bool transitions(bool rolling) {
 const proc::CharacterRecipe recipe{};
 const auto rig=proc::generate_humanoid_rig(recipe).rig;
 const auto mesh=generate_humanoid_mesh(recipe,rig);
 CHECK(mesh.status);
 proc::Terrain terrain{33,33,16,16,{},{}};
 for(int z=0;z<33;++z) for(int x=0;x<33;++x)
  terrain.heights.push_back(rolling?0.075*std::sin(0.65*z)+0.03*x:0.0);
 const LocomotionSettings settings{Gait::Idle,3,3,rolling?30.0:0.0};
 const std::array<GaitSegment,7> segments{{
  {Gait::Idle,2},{Gait::Walk,2},{Gait::Walk,2},{Gait::Run,2},
  {Gait::Run,4},{Gait::Walk,2},{Gait::Idle,2}
 }};
 const auto sample=[&](double t,LocomotionFrame& f) {
  return sample_locomotion(rig,terrain,settings,{segments},t,f);
 };
 LocomotionFrame prev;
 bool saw_flight=false,saw_double=false;
 for(int i=0;i<=456;++i) {
  const double t=static_cast<double>(i)/60.0;
  LocomotionFrame frame;
  CHECK(sample(t,frame));
  const auto& feet=frame.feet;
  if(t<=1.0||t>=7.11) {
   CHECK(frame.forward_speed==0&&feet[0].planted&&feet[1].planted);
  }
  if(t>=2.0&&t<=3.0) {
   CHECK(std::abs(frame.forward_speed-recipe.leg_length*1.20)<1e-9);
   CHECK(feet[0].planted||feet[1].planted);
   saw_double|=feet[0].planted&&feet[1].planted;
  }
  if(t>=3.86&&t<5.25) {
   CHECK(std::abs(frame.forward_speed-recipe.leg_length*1.95/0.7)<1e-9);
   saw_flight|=!feet[0].planted&&!feet[1].planted;
  }
  if(i>0) {
   if(t<=5.25) CHECK(frame.forward_speed>=prev.forward_speed-1e-9);
   else CHECK(frame.forward_speed<=prev.forward_speed+1e-9);
   CHECK(std::abs(frame.forward_speed-prev.forward_speed)<0.06);
   CHECK(ik_length(ik_sub(frame.motion.translation,prev.motion.translation))<0.065);
   if(t<=1.0||t>7.13) CHECK(ik_length(ik_sub(frame.motion.translation,prev.motion.translation))<1e-9);
  }
  for(std::size_t side=0;side<2;++side) {
   const auto& foot=feet[side];
   CHECK(foot.sole.y>=foot.ground.position.y+settings.contact.sole_clearance-1e-9);
   if(i>0&&foot.planted&&prev.feet[side].planted)
    CHECK(ik_length(ik_sub(foot.sole,prev.feet[side].sole))<1e-8);
  }
  if(i%3==0) CHECK(evaluate_character_deformation(mesh.mesh,frame.pose.skinning).valid);
  prev=std::move(frame);
 }
 CHECK(saw_flight&&saw_double);
 const double travel=recipe.leg_length*(0.60+1.20+1.575+3.90+1.575+0.60);
 const auto& end=prev.motion.translation;
 CHECK(std::abs(std::hypot(end.x-settings.start_x,end.z-settings.start_z)-travel)<1e-8);
 // Check each join from either side, including joins between different periods.
 for(double t:{1.0,2.0,3.0,3.85,5.25,6.10,7.10}) {
  LocomotionFrame a,b;
  CHECK(sample(t+1e-7,b)&&sample(t-1e-7,a));
  for(std::size_t i=0;i<rig.joints.size();++i)
   CHECK(ik_length(ik_sub(a.pose.world[i].position,b.pose.world[i].position))<1e-5);
 }
 // Keep the same stride clock across a running jump and return to idle.
 const std::array<Jump,1> jumps{{{4.06,4.58}}};
 const LocomotionTrack track{segments,jumps};
 for(int i=0;i<=480;++i) {
  LocomotionFrame frame;
  const double time=static_cast<double>(i)/60.0;
  if(!sample_locomotion(rig,terrain,settings,track,time,frame)) {
   std::cerr<<"Combined track failed at "<<time<<'\n';
   return false;
  }
  if(time>=4.06&&time<4.58) {
   CHECK(frame.jump_phase==JumpPhase::Flight);
   CHECK(!frame.feet[0].planted&&!frame.feet[1].planted);
  }
  if(time>4.84) {
   LocomotionFrame expected;
   CHECK(sample(time,expected));
   CHECK(ik_length(ik_sub(expected.motion.translation,frame.motion.translation))<1e-9);
  }
  if(time>=3.84&&time<=4.84) CHECK(evaluate_character_deformation(mesh.mesh,frame.pose.skinning).valid);
 }
 const std::array<GaitSegment,1> invalid{{{Gait::Walk,0}}};
 CHECK(!sample_locomotion(rig,terrain,settings,{invalid},1.0,prev));
 CHECK(prev.feet[0].planted&&prev.feet[1].planted&&prev.forward_speed==0);
 return true;
}
}

int main() { return transitions(false)&&transitions(true)?0:1; }
