#include "character_session.hpp"
#include "mtbx/character/two_bone_ik.hpp"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace mtb::editor {
namespace rt=mtbx::character;
namespace pg=mtbx::procgen;
namespace {
using Vec=pg::Vec3;
Vec lift(int tick,double scale) {
 const double angle=tick*std::numbers::pi/180.;
 return {scale*.58*std::sin(angle),scale*(.18-.35*std::cos(angle)),0};
}
}

bool CharacterSession::configure(const character::CharacterModel& model) {
 using character::Body;
 const double height=model.body(Body::Height);
 const double s=height/1.8;
 const auto width=[&](Body b){return s*(.75+.5*model.body(b));};
 // Arms and legs in the editor are girth controls. Preserve the generated
 // rig's length ratios so the stride and reach limits scale together.
 const double shoulders=.44*width(Body::Shoulders),hips=.32*width(Body::Hips);
 if(!rig_.joints.empty()&&recipe_.height==height&&recipe_.shoulder_width==shoulders&&
    recipe_.hip_width==hips) return true;
 recipe_={height,shoulders,hips,.62*s,.92*s};
 auto generated=pg::generate_humanoid_rig(recipe_);
 if(!generated.status) return false;
 rig_=std::move(generated.rig);++revision_;
 return reset(scene_);
}

bool CharacterSession::reset(Scene scene) {
 if(rig_.joints.empty()) return false;
 scene_=scene;
 tick_=0;stride_time_=0;yaw_=0;rag_={};contacts_={};climb_={};frame_={};
 body_={};solids_.clear();terrain_={};
 const double s=scale();
 body_.radius*=s;body_.height=recipe_.height;
 if(scene==Scene::Live) {
  solids_={{1,{0,-.95*s,0},{7*s,.25*s,7*s}},
           {2,lift(0,s),{1.7*s,.17*s,2.0*s}},
           {3,{0,.45*s,4.6*s},{2.25*s,1.15*s,.18*s}},
           {4,{-3*s,-.12*s,1.5*s},{.7*s,.58*s,1.2*s},rt::quaternion_from_euler_degrees(0,25,0)},
           {5,{3*s,-.22*s,-1*s},{.85*s,.48*s,.85*s}}};
  // Keep the sandbox bounded, including during a fall.
  for(double side:{-1.,1.}) {
   solids_.push_back({solids_.size()+1,{side*7*s,s,0},{.12*s,2*s,7*s}});
   solids_.push_back({solids_.size()+1,{0,s,side*7*s},{7*s,2*s,.12*s}});
  }
  body_.support=2;
  return rt::sample_body_gait(rig_,body_,rt::Gait::Idle,0,0,frame_);
 }
 if(scene==Scene::Climb) {
  solids_={{1,{0,-.2*s,0},{5*s,.2*s,5*s}},
           {2,{0,.6*s,2*s},{1.45*s,.6*s,2*s}}};
 } else {
  terrain_={2,129,10*s,32*s,{},{}};
  for(int i=0;i<=128;++i) {
   const double z=i*.25-4.;
   const double h=scene==Scene::Rolling?.108*std::sin(1.54*z)+.036*std::sin(2.55*z):
                  scene==Scene::Uphill?.16*z:0.;
   terrain_.heights.insert(terrain_.heights.end(),{h*s,h*s});
  }
 }
 return seek(0);
}

bool CharacterSession::seek(int tick) {
 if(scene_==Scene::Live||tick<0||tick>duration()) return false;
 const double s=scale();
 if(scene_==Scene::Climb) {
  if(!rt::sample_climb(rig_,{{0,0,-.36*s},0,.36*s,1.2*s},tick/120.,climb_)) return false;
 } else {
  using rt::Gait;
  constexpr std::array<rt::GaitSegment,7> track{{
   {Gait::Idle,2},{Gait::Walk,2},{Gait::Walk,2},{Gait::Run,2},
   {Gait::Run,4},{Gait::Walk,2},{Gait::Idle,2}}};
  constexpr std::array<rt::Jump,1> jump{{{4.06,4.58}}};
  rt::LocomotionSettings settings{Gait::Idle,5*s,4*s,0};
  settings.contact.sole_clearance=.012*s;
  if(!rt::sample_locomotion(rig_,terrain_,settings,{track,jump},tick*rt::physics_step,frame_))
   return false;
 }
 tick_=tick;
 return true;
}

bool CharacterSession::step(Input input,const rt::CharacterPose* impact_pose) {
 if(rig_.joints.empty()) return false;
 if(scene_!=Scene::Live) return seek(tick_==duration()?0:tick_+1);
 const double s=scale();
 auto& platform=solids_[1];
 platform.displacement=rt::ik_sub(lift(tick_+1,s),platform.center);
 if(input.impact&&!ragdoll()) {
  auto velocity=body_.velocity;
  if(body_.support==2) velocity=rt::ik_add_scaled(velocity,platform.displacement,1/rt::physics_step);
  const auto kick=rt::rotate(rt::quaternion_from_euler_degrees(0,yaw_,0),{s,s,8*s});
  // Preserve the visible joint directions on impact. Animated translations
  // and scales must not change the ragdoll's fixed link lengths.
  auto launch=frame_.pose;
  if(impact_pose&&impact_pose->world.size()==rig_.joints.size()){
   for(std::size_t i=1;i<rig_.joints.size();++i){
    const auto parent=std::size_t(rig_.joints[i].parent);
    const auto delta=rt::ik_sub(impact_pose->world[i].position,impact_pose->world[parent].position);
    const auto length=rt::ik_length(rt::ik_sub(rig_.joints[i].bind_position,rig_.joints[parent].bind_position));
    const auto distance=rt::ik_length(delta);
    if(distance<1.e-8){launch=frame_.pose;break;}
    auto& joint=launch.world[i];
    joint.position=rt::ik_add_scaled(launch.world[parent].position,delta,length/distance);
    joint.rotation=impact_pose->world[i].rotation;
    const auto q=joint.rotation;
    launch.skinning[i].translation=rt::ik_sub(joint.position,rig_.joints[i].bind_position);
    launch.skinning[i].rotation={q.x,q.y,q.z,q.w};
   }
  }
  if(!rag_.start(rig_,launch,velocity)||!rag_.impact(3,kick)) return false;
 }
 if(ragdoll()) {
  if(input.recover&&!rag_.recover(solids_,yaw_)) return false;
  if(!rag_.advance(solids_)) return false;
  if(state()==rt::RagdollState::Recovered) {
   body_=rag_.body();body_.height=recipe_.height;stride_time_=0;contacts_={};
   if(!rt::sample_body_gait(rig_,body_,rt::Gait::Idle,yaw_,0,frame_)) return false;
   rag_={};
  }
 } else {
  auto next=body_;
  const double amount=std::hypot(input.x,input.z);
  const double facing=amount>0?std::atan2(input.x,input.z)*180/std::numbers::pi:yaw_;
  const double speed=s*(input.run?.92*1.95/.7:1.104);
  next.velocity.x=input.x*speed/std::max(1.,amount);
  next.velocity.z=input.z*speed/std::max(1.,amount);
  if(input.jump&&next.support) next.velocity.y=5.1*std::sqrt(s);
  rt::Contacts3D hit;
  if(!rt::advance_character_3d(solids_,next,hit)) return false;
  auto travel=rt::ik_sub(next.feet,body_.feet);
  if(body_.support==2&&!input.jump) travel=rt::ik_sub(travel,platform.displacement);
  const double distance=std::hypot(travel.x,travel.z);
  const auto gait=amount==0||distance<1e-6?rt::Gait::Idle:input.run?rt::Gait::Run:rt::Gait::Walk;
  const double time=gait==rt::Gait::Idle?0:stride_time_+distance/speed;
  if(!rt::sample_body_gait(rig_,next,gait,facing,time,frame_)) return false;
  body_=next;contacts_=hit;yaw_=facing;stride_time_=time;
 }
 platform.center=lift(++tick_,s);
 return true;
}

const rt::CharacterPose& CharacterSession::pose() const {
 if(scene_==Scene::Climb) return climb_.pose;
 return ragdoll()?rag_.pose():frame_.pose;
}
}
