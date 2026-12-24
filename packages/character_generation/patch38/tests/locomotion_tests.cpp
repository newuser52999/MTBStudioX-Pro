#include "mtbx/character/locomotion.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <utility>

namespace {
using namespace mtbx::character;
namespace proc=mtbx::procgen;
using Vec=proc::Vec3;
constexpr double tolerance=1.0e-8;

double distance(Vec a,Vec b) { return ik_length(ik_sub(a,b)); }

#define CHECK(condition) do { if(!(condition)) { \
 std::cerr<<__LINE__<<": " #condition " failed\n"; return false; } } while(false)

proc::Terrain terrain(bool rolling) {
 proc::Terrain t{33,33,16,16,{},{}};
 for(unsigned z=0;z<t.samples_z;++z) {
  for(unsigned x=0;x<t.samples_x;++x) {
   const double h=0.08*std::sin(0.7*z)+0.06*std::cos(0.9*x)+0.02*x;
   t.heights.push_back(rolling?h:0.0);
  }
 }
 return t;
}

bool clearance() {
 const auto rig=proc::generate_humanoid_rig({}).rig;
 const auto ground=terrain(false);
 LocomotionSettings settings{};
 settings.gait=Gait::Idle;
 LocomotionFrame relaxed,wide;
 CHECK(sample_locomotion(rig,ground,settings,0,relaxed));
 settings.arm_clearance_degrees=20;
 CHECK(sample_locomotion(rig,ground,settings,0,wide));
 CHECK(wide.pose.world[7].position.x<relaxed.pose.world[7].position.x);
 CHECK(wide.pose.world[11].position.x>relaxed.pose.world[11].position.x);
 for(unsigned i=0;i<2;++i)
  CHECK(distance(relaxed.feet[i].sole,wide.feet[i].sole)<tolerance);
 return true;
}

bool exercise(Gait gait,bool rolling) {
 const proc::CharacterRecipe recipe{};
 const auto rig=proc::generate_humanoid_rig(recipe).rig;
 const auto mesh=generate_humanoid_mesh(recipe,rig);
 CHECK(mesh.status);
 const auto t=terrain(rolling);
 const bool running=gait==Gait::Run;
 const double period=running?0.7:1.0;
 LocomotionSettings settings{gait,4.0,4.0,rolling?60.0:0.0};
 const auto heading=quaternion_from_euler_degrees(0,settings.heading_degrees,0);
 const auto forward=rotate(heading,{0,0,1});
 const MeshSettings resolution{};
 const auto rows=resolution.latitude_rings+1U;
 const auto cols=resolution.longitude_segments+1U;
 int flight=0,both=0;
 std::array<int,2> landings{};
 std::array<double,2> maximum_lift{};
 LocomotionFrame previous,first;
 constexpr int samples=60;
 for(int i=0;i<=2*samples;++i) {
  LocomotionFrame frame;
  CHECK(sample_locomotion(rig,t,settings,i*period/samples,frame));
  if(i==0) first=frame;
  const auto& world=frame.pose.world;
  CHECK(world.size()==rig.joints.size());
  for(std::size_t j=1;j<world.size();++j) {
   const auto parent=static_cast<std::size_t>(rig.joints[j].parent);
   const auto bind=distance(rig.joints[j].bind_position,rig.joints[parent].bind_position);
   CHECK(std::abs(distance(world[j].position,world[parent].position)-bind)<tolerance);
  }
  const auto deformed=evaluate_character_deformation(mesh.mesh,frame.pose.skinning);
  CHECK(deformed.valid);
  const auto& feet=frame.feet;
  if(feet[0].planted&&feet[1].planted) ++both;
  if(!feet[0].planted&&!feet[1].planted) ++flight;
  for(std::size_t side=0;side<2;++side) {
   const auto& foot=feet[side];
   CHECK(rig.joints[foot.joint].name==(side==0?"left_foot":"right_foot"));
   const auto sole_index=(foot.joint*rows+rows-1U)*cols;
   const auto& sole=deformed.positions.at(sole_index);
   CHECK(distance(sole,foot.sole)<tolerance);
   TerrainSurfaceSample surface;
   CHECK(sample_terrain_surface(t,sole.x,sole.z,surface));
   const double lift=sole.y-surface.position.y-settings.contact.sole_clearance;
   CHECK(lift>=-tolerance);
   maximum_lift[side]=std::max(maximum_lift[side],lift);
   if(foot.planted) {
    CHECK(std::abs(lift)<tolerance);
    CHECK(distance(rotate(world[foot.joint].rotation,{0,1,0}),surface.normal)<tolerance);
    if(i>0&&previous.feet[side].planted)
     CHECK(distance(sole,previous.feet[side].sole)<tolerance);
    else if(i>0) ++landings[side];
   }
   // Every vertex of the tilted shoe must clear the terrain.
   for(std::size_t v=foot.joint*rows*cols;v<(foot.joint+1U)*rows*cols;++v) {
    const auto& p=deformed.positions[v];
    CHECK(sample_terrain_surface(t,p.x,p.z,surface));
    CHECK(p.y>=surface.position.y-tolerance);
   }
   if(i>0) CHECK(distance(previous.feet[side].sole,sole)<0.10);
  }
  if(i>0) CHECK(std::abs(frame.motion.translation.y-previous.motion.translation.y)<0.05);
  if(i==samples) {
   const auto delta=ik_sub(frame.motion.translation,first.motion.translation);
   CHECK(std::abs(ik_dot(delta,forward)-recipe.leg_length*(running?1.95:1.20))<tolerance);
   if(!rolling) for(std::size_t j=0;j<world.size();++j)
    CHECK(distance(ik_sub(world[j].position,first.pose.world[j].position),delta)<tolerance);
  }
  previous=std::move(frame);
 }
 CHECK(running?(flight>0&&both==0):(flight==0&&both>0));
 for(std::size_t side=0;side<2;++side) {
  CHECK(landings[side]==2);
  CHECK(maximum_lift[side]>(running?0.25:0.09));
 }
 // At left touchdown the opposite hand leads.
 const auto& pose=first.pose.world;
 CHECK(ik_dot(ik_sub(pose[13].position,pose[9].position),forward)>0.2);
 return true;
}

bool scaled_stride() {
 proc::CharacterRecipe recipe;
 recipe.height=1.44;
 recipe.hip_width=0.256;
 recipe.shoulder_width=0.352;
 recipe.arm_length=0.496;
 recipe.leg_length=0.736;
 const auto rig=proc::generate_humanoid_rig(recipe).rig;
 const auto mesh=generate_humanoid_mesh(recipe,rig);
 CHECK(mesh.status);
 // The left foot crosses the crest halfway between two level anchors.
 const double stride=1.20*recipe.leg_length;
 const double crest=2.0*stride;
 proc::Terrain ridge{2,9,4,4.0*stride,{},{}};
 for(int i=0;i<9;++i) ridge.heights.insert(ridge.heights.end(),2U,i==4?0.10:0.0);
 LocomotionSettings settings{Gait::Walk,2.0,crest-0.8*stride};
 settings.contact.sole_clearance=0.035;
 LocomotionFrame start,mid,end;
 CHECK(sample_locomotion(rig,ridge,settings,0.0,start));
 CHECK(sample_locomotion(rig,ridge,settings,0.8,mid));
 CHECK(sample_locomotion(rig,ridge,settings,1.0,end));
 CHECK(std::abs(end.motion.translation.z-start.motion.translation.z-stride)<tolerance);
 CHECK(std::abs(start.feet[0].sole.y-settings.contact.sole_clearance)<tolerance);
 CHECK(std::abs(end.feet[0].sole.y-settings.contact.sole_clearance)<tolerance);
 CHECK(!mid.feet[0].planted&&mid.feet[1].planted);
 CHECK(std::abs(mid.feet[0].sole.z-crest)<tolerance);
 CHECK(std::abs(mid.feet[0].ground.position.y-0.10)<tolerance);
 CHECK(mid.feet[0].sole.y>0.10+settings.contact.sole_clearance+0.08);
 for(int i=0;i<=50;++i) {
  LocomotionFrame frame;
  CHECK(sample_locomotion(rig,ridge,settings,static_cast<double>(i)/50.0,frame));
  const auto deformed=evaluate_character_deformation(mesh.mesh,frame.pose.skinning);
  CHECK(deformed.valid);
  for(const auto& p:deformed.positions) {
   TerrainSurfaceSample sample;
   CHECK(sample_terrain_surface(ridge,p.x,p.z,sample));
   CHECK(p.y>=sample.position.y-tolerance);
  }
 }
 return true;
}

bool boundaries() {
 const auto rig=proc::generate_humanoid_rig({}).rig;
 const auto t=terrain(true);
 LocomotionSettings s{Gait::Run,3,3,90};
 LocomotionFrame frame,fast;
 CHECK(sample_locomotion(rig,t,s,0.45,frame));
 s.playback_rate=2;
 CHECK(sample_locomotion(rig,t,s,0.225,fast));
 for(std::size_t i=0;i<rig.joints.size();++i)
  CHECK(distance(fast.pose.world[i].position,frame.pose.world[i].position)<tolerance);
 s.playback_rate=1;
 // A seek across a phase boundary must not cause a jump in either leg.
 for(double time:{0.36*0.7,0.35,0.86*0.7,0.7}) {
  LocomotionFrame before,after;
  CHECK(sample_locomotion(rig,t,s,time-1.0e-7,before));
  CHECK(sample_locomotion(rig,t,s,time+1.0e-7,after));
  for(std::size_t i=0;i<rig.joints.size();++i)
   CHECK(distance(before.pose.world[i].position,after.pose.world[i].position)<1.0e-5);
 }
 const auto saved=frame.motion.translation;
 const auto saved_sole=frame.feet[0].sole;
 CHECK(!sample_locomotion(rig,t,s,-1,frame));
 CHECK(!sample_locomotion(rig,t,s,std::numeric_limits<double>::quiet_NaN(),frame));
 CHECK(!sample_locomotion(rig,t,s,100,frame));
 auto broken=rig;
 broken.joints[15].parent=1;
 CHECK(!sample_locomotion(broken,t,s,0,frame));
 broken=rig;
 broken.joints[16].name="left_foot";
 CHECK(!sample_locomotion(broken,t,s,0,frame));
 auto invalid=t;
 invalid.heights.pop_back();
 CHECK(!sample_locomotion(rig,invalid,s,0,frame));
 const proc::Terrain steep{2,2,16,16,{0,32,0,32},{}};
 CHECK(!sample_locomotion(rig,steep,s,0,frame));
 s.arm_clearance_degrees=std::numeric_limits<double>::quiet_NaN();
 CHECK(!sample_locomotion(rig,t,s,0,frame));
 s.arm_clearance_degrees=37;
 CHECK(!sample_locomotion(rig,t,s,0,frame));
 s.arm_clearance_degrees=0;
 s.playback_rate=0;
 CHECK(!sample_locomotion(rig,t,s,0,frame));
 CHECK(distance(saved,frame.motion.translation)==0.0&&distance(saved_sole,frame.feet[0].sole)==0.0);
 CHECK(frame.pose.world.size()==rig.joints.size());
 return true;
}
} // namespace

int main() {
 for(const auto gait:{Gait::Walk,Gait::Run}) {
  for(bool rolling:{false,true}) {
   if(!exercise(gait,rolling)) {
    std::cerr<<"gait="<<static_cast<int>(gait)<<" rolling="<<rolling<<'\n';
    return 1;
   }
  }
 }
 return clearance()&&scaled_stride()&&boundaries()?0:2;
}
