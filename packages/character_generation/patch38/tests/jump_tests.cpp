#include "mtbx/character/locomotion.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <limits>
#include <utility>

namespace {
using namespace mtbx::character;
namespace proc=mtbx::procgen;
#define CHECK(expr) do { if(!(expr)) { std::cerr<<__LINE__<<": " #expr " failed\n"; return false; } } while(false)
constexpr double eps=1e-8;

bool jump_on_slope(Gait gait,double slope) {
 const proc::CharacterRecipe recipe{};
 const auto rig=proc::generate_humanoid_rig(recipe).rig;
 const auto mesh=generate_humanoid_mesh(recipe,rig);
 CHECK(mesh.status);
 const proc::Terrain terrain{2,2,16,16,{0,0,16*slope,16*slope},{}};
 const LocomotionSettings settings{gait,4,3};
 const std::array<Jump,1> jumps{{{0.9,1.4}}};
 const auto sample=[&](double t,LocomotionFrame& f) {
  return sample_locomotion(rig,terrain,settings,{{},jumps},t,f);
 };
 LocomotionFrame launch,landing,apex;
 CHECK(sample(0.9,launch)&&sample(1.4,landing)&&sample(1.15,apex));
 CHECK(launch.jump_phase==JumpPhase::Flight&&landing.jump_phase==JumpPhase::Landing);
 const auto& a=launch.motion.translation;
 const auto& b=landing.motion.translation;
 CHECK(std::abs(apex.motion.translation.y-(a.y+b.y)*0.5-9.81*0.5*0.5/8)<eps);
 if(gait!=Gait::Idle) CHECK(b.z>a.z);
 if(gait==Gait::Idle) CHECK(std::abs(b.z-a.z)<eps);
 CHECK(landing.feet[0].planted||landing.feet[1].planted);
 LocomotionFrame previous;
 bool dipped=false,absorbed=false;
 for(int tick=60;tick<=180;++tick) {
  const double t=static_cast<double>(tick)/100;
  LocomotionFrame frame,base;
  if(!sample(t,frame)) { std::cerr<<"sample failed at "<<t<<'\n'; return false; }
  CHECK(sample_locomotion(rig,terrain,settings,t,base));
  const auto& root=frame.motion.translation;
  const auto& world=frame.pose.world;
  const auto deformed=evaluate_character_deformation(mesh.mesh,frame.pose.skinning);
  if(!deformed.valid) {
   std::cerr<<"mesh failed at "<<t<<", triangle "<<deformed.findings.front().element_index<<'\n';
   return false;
  }
  for(const auto& p:deformed.positions) CHECK(p.y+eps>=slope*p.z);
  for(std::size_t i=1;i<world.size();++i) {
   const auto parent=static_cast<std::size_t>(rig.joints[i].parent);
   const double bind=ik_length(ik_sub(rig.joints[i].bind_position,rig.joints[parent].bind_position));
   CHECK(std::abs(ik_length(ik_sub(world[i].position,world[parent].position))-bind)<eps);
  }
  if(t>=0.9&&t<1.4) {
   CHECK(frame.jump_phase==JumpPhase::Flight);
   const double u=(t-0.9)/0.5;
   CHECK(std::abs(root.y-std::lerp(a.y,b.y,u)-0.5*9.81*0.25*u*(1-u))<eps);
   CHECK(std::abs(root.z-std::lerp(a.z,b.z,u))<eps);
   CHECK(!frame.feet[0].planted&&!frame.feet[1].planted);
  } else {
   const double drop=base.motion.translation.y-root.y;
   if(frame.jump_phase==JumpPhase::Preparation) dipped|=drop>0.035;
   else if(frame.jump_phase==JumpPhase::Landing) absorbed|=drop>0.035;
   else CHECK(ik_length(ik_sub(base.motion.translation,root))<eps);
  }
  for(std::size_t i=0;i<2;++i) {
   const auto& foot=frame.feet[i];
   const double clearance=foot.sole.y-foot.ground.position.y;
   CHECK(clearance+eps>=settings.contact.sole_clearance);
   if(foot.planted) {
    CHECK(std::abs(clearance-settings.contact.sole_clearance)<eps);
    if(tick>60&&previous.feet[i].planted)
     CHECK(ik_length(ik_sub(previous.feet[i].sole,foot.sole))<eps);
   }
  }
  previous=std::move(frame);
 }
 CHECK(dipped&&absorbed);
 // The horizontal velocity of a contacting sole approaches zero at the seam.
 LocomotionFrame just_before,just_after,ground;
 CHECK(sample(1.4-1e-5,just_before)&&sample(0.9+1e-5,just_after));
 CHECK(sample_locomotion(rig,terrain,settings,0.9,ground));
 for(std::size_t i=0;i<2;++i) {
  if(ground.feet[i].planted)
   CHECK(std::abs(ground.feet[i].sole.z-just_after.feet[i].sole.z)<1e-7);
  if(landing.feet[i].planted)
   CHECK(std::abs(landing.feet[i].sole.z-just_before.feet[i].sole.z)<1e-7);
 }
 for(double t:{0.68,0.9,1.4,1.66}) {
  LocomotionFrame before,after;
  CHECK(sample(t-1e-7,before)&&sample(t+1e-7,after));
  for(std::size_t i=0;i<rig.joints.size();++i)
   CHECK(ik_length(ik_sub(after.pose.world[i].position,before.pose.world[i].position))<1e-5);
 }
 return true;
}

bool invalid_flights() {
 const auto rig=proc::generate_humanoid_rig({}).rig;
 const proc::Terrain flat{2,2,12,12,{0,0,0,0},{}};
 LocomotionSettings settings{Gait::Run,2,2};
 LocomotionFrame output;
 CHECK(sample_locomotion(rig,flat,settings,0.0,output));
 const auto original=output.motion.translation;
 const auto rejected=[&](Jump jump) {
  const std::array<Jump,1> jumps{jump};
  return !sample_locomotion(rig,flat,settings,{{},jumps},1.0,output);
 };
 CHECK(rejected({0.9,0.8}));
 CHECK(rejected({0.9,std::numeric_limits<double>::quiet_NaN()}));
 CHECK(rejected({0.9,1.0})); // landing coincides with running flight
 CHECK(rejected({0.9,6.0})); // outside the terrain
 const std::array<Jump,2> overlap{{{0.9,1.4},{1.6,2.1}}};
 CHECK(!sample_locomotion(rig,flat,settings,{{},overlap},1.0,output));
 CHECK(ik_length(ik_sub(original,output.motion.translation))==0.0);
 CHECK(output.jump_phase==JumpPhase::None&&output.pose.world.size()==rig.joints.size());
 return true;
}
}

int main() {
 for(auto gait:{Gait::Idle,Gait::Walk,Gait::Run})
  for(double slope:{0.0,0.12,-0.12})
   if(!jump_on_slope(gait,slope)) {
    std::cerr<<"gait "<<static_cast<int>(gait)<<", slope "<<slope<<'\n';
    return 1;
   }
 return invalid_flights()?0:2;
}
