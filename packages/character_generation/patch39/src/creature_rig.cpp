#include "mtbx/character/creature_rig.hpp"
#include <cmath>
#include <cstddef>
#include <string>
#include <utility>
namespace mtbx::character {
namespace {
bool finite(double x) noexcept { return std::isfinite(x); }
void add_joint(procgen::CharacterRig& rig,std::string name,std::int32_t parent,
               procgen::Vec3 position) {
 rig.joints.push_back({std::move(name),parent,position});
}
std::int32_t index_of(const procgen::CharacterRig& rig) noexcept {
 return static_cast<std::int32_t>(rig.joints.size()-1U);
}
void add_chain(procgen::CharacterRig& rig,const std::string& prefix,std::int32_t parent,
               procgen::Vec3 start,procgen::Vec3 end,std::uint8_t segments) {
 auto previous=parent;
 for(std::uint8_t i=1;i<=segments;++i) {
  const double t=static_cast<double>(i)/static_cast<double>(segments);
  add_joint(rig,prefix+"_"+std::to_string(i),previous,
   {start.x+(end.x-start.x)*t,start.y+(end.y-start.y)*t,start.z+(end.z-start.z)*t});
  previous=index_of(rig);
 }
}
void add_leg(procgen::CharacterRig& rig,const std::string& name,std::int32_t parent,
             double x,double y,double z,double length,bool insect) {
 const double upper_fraction=insect?(1.0/3.0):0.45;
 const double lower_fraction=insect?(2.0/3.0):0.82;
 const double bend_sign=insect?(z<0.0?-1.0:1.0):(x<0.0?-1.0:1.0);
 add_joint(rig,name+"_upper",parent,{x,y-length*upper_fraction,z});
 const auto upper=index_of(rig);
 add_joint(rig,name+"_lower",upper,{x+bend_sign*0.10,y-length*lower_fraction,z});
 const auto lower=index_of(rig);
 if(insect) add_joint(rig,name+"_foot",lower,{x+bend_sign*0.18,y-length,z});
 else add_joint(rig,name+"_foot",lower,{x+0.12,y-length,z});
}
}
bool validate_creature_rig(const procgen::CharacterRig& rig) noexcept {
 if(rig.joints.size()<2U||rig.joints.size()>128U) return false;
 for(std::size_t i=0;i<rig.joints.size();++i) {
  const auto& j=rig.joints[i];
  if(j.name.empty()||!finite(j.bind_position.x)||!finite(j.bind_position.y)||
     !finite(j.bind_position.z)) return false;
  if(i==0U) { if(j.parent!=-1) return false; }
  else if(j.parent<0||static_cast<std::size_t>(j.parent)>=i) return false;
  for(std::size_t k=0;k<i;++k) if(rig.joints[k].name==j.name) return false;
 }
 return true;
}
CreatureRigResult generate_creature_rig(const CreatureRecipe& r) {
 CreatureRigResult out{};
 const bool has_legs=r.kind==CreatureKind::Quadruped||
  r.kind==CreatureKind::Bird||r.kind==CreatureKind::Insect;
 if(!finite(r.body_length)||!finite(r.body_height)||!finite(r.body_width)||
    !finite(r.leg_length)||!finite(r.neck_length)||!finite(r.tail_length)||
    !finite(r.appendage_span)||r.body_length<=0.05||r.body_height<=0.05||
    r.body_width<=0.05||r.leg_length<0.0||(has_legs&&r.leg_length<=0.05)||
    r.neck_length<0.0||r.tail_length<0.0||r.appendage_span<0.0||
    r.body_length>20.0||r.body_height>20.0||r.body_width>20.0||
    r.leg_length>20.0||r.neck_length>20.0||r.tail_length>20.0||
    r.appendage_span>40.0) {
  out.status={CreatureError::InvalidDimensions,"creature dimensions must be finite and within supported bounds"}; return out;
 }
 if(r.body_segments<1U||r.body_segments>12U||r.tail_segments>12U||
    r.neck_segments>8U) {
  out.status={CreatureError::InvalidSegments,"body, tail or neck segment count is outside supported bounds"}; return out;
 }
 const double half=r.body_length*0.5, side=r.body_width*0.5;
 add_joint(out.rig,"root",-1,{0.0,0.0,0.0});
 add_joint(out.rig,"body",0,{0.0,r.body_height,0.0});
 const auto body=index_of(out.rig);
 add_chain(out.rig,"spine",body,{0.0,r.body_height,0.0},
  {half*0.55,r.body_height,0.0},r.body_segments);
 const auto spine_end=index_of(out.rig);
 switch(r.kind) {
 case CreatureKind::Quadruped: {
  add_chain(out.rig,"neck",spine_end,{half*0.55,r.body_height,0.0},
   {half*0.55+r.neck_length,r.body_height+0.12,0.0},r.neck_segments);
  add_joint(out.rig,"head",index_of(out.rig),
   {half*0.55+r.neck_length+0.12,r.body_height+0.12,0.0});
  const auto head=index_of(out.rig);
  add_joint(out.rig,"jaw",head,{half*0.55+r.neck_length+0.18,r.body_height-0.02,0.0});
  add_chain(out.rig,"tail",body,{-half,r.body_height,0.0},
   {-half-r.tail_length,r.body_height*0.8,0.0},r.tail_segments);
  add_leg(out.rig,"front_left",body,half*0.35,r.body_height,-side,r.leg_length,false);
  add_leg(out.rig,"front_right",body,half*0.35,r.body_height,side,r.leg_length,false);
  add_leg(out.rig,"rear_left",body,-half*0.4,r.body_height,-side,r.leg_length,false);
  add_leg(out.rig,"rear_right",body,-half*0.4,r.body_height,side,r.leg_length,false);
  break;
 }
 case CreatureKind::Bird: {
  add_chain(out.rig,"neck",spine_end,{half*0.55,r.body_height,0.0},
   {half*0.55+r.neck_length,r.body_height+0.2,0.0},r.neck_segments);
  add_joint(out.rig,"head",index_of(out.rig),
   {half*0.55+r.neck_length+0.1,r.body_height+0.2,0.0});
  add_joint(out.rig,"beak",index_of(out.rig),
   {half*0.55+r.neck_length+0.32,r.body_height+0.16,0.0});
  add_chain(out.rig,"tail",body,{-half,r.body_height,0.0},
   {-half-r.tail_length,r.body_height+0.08,0.0},r.tail_segments);
  for(const auto side_sign:{-1.0,1.0}) {
   const std::string wing=side_sign<0.0?"left_wing":"right_wing";
   add_joint(out.rig,wing+"_root",body,{0.0,r.body_height,side_sign*side});
   const auto root=index_of(out.rig);
   add_chain(out.rig,wing,root,{0.0,r.body_height,side_sign*side},
    {0.0,r.body_height+0.05,side_sign*(side+r.appendage_span*0.5)},3U);
   add_leg(out.rig,side_sign<0.0?"left_leg":"right_leg",body,
    -half*0.15,r.body_height,side_sign*side*0.5,r.leg_length,false);
  }
  break;
 }
 case CreatureKind::Serpent: {
  add_joint(out.rig,"head",spine_end,{half*0.65,r.body_height+0.08,0.0});
  add_joint(out.rig,"jaw",index_of(out.rig),{half*0.75,r.body_height-0.02,0.0});
  add_chain(out.rig,"tail",body,{-half,r.body_height,0.0},
   {-half-r.tail_length,r.body_height*0.65,0.0},r.tail_segments);
  break;
 }
 case CreatureKind::Insect: {
  add_joint(out.rig,"head",spine_end,{half*0.65,r.body_height+0.05,0.0});
  const auto head=index_of(out.rig);
  add_joint(out.rig,"left_antenna",head,{half*0.9,r.body_height+0.35,-side*0.3});
  add_joint(out.rig,"right_antenna",head,{half*0.9,r.body_height+0.35,side*0.3});
  add_chain(out.rig,"abdomen",body,{-half*0.2,r.body_height,0.0},
   {-half-r.tail_length,r.body_height*0.8,0.0},r.tail_segments);
  for(std::uint8_t i=0;i<3U;++i) {
   const double x=half*0.35-static_cast<double>(i)*half*0.65;
   add_leg(out.rig,"left_leg_"+std::to_string(i),body,x,r.body_height,-side,
    r.leg_length,true);
   add_leg(out.rig,"right_leg_"+std::to_string(i),body,x,r.body_height,side,
    r.leg_length,true);
  }
  if(r.appendage_span>0.0) {
   for(const auto side_sign:{-1.0,1.0}) {
    const std::string name=side_sign<0.0?"left_wing":"right_wing";
    add_joint(out.rig,name+"_root",body,{0.0,r.body_height,side_sign*side});
    add_joint(out.rig,name+"_tip",index_of(out.rig),
     {0.0,r.body_height+0.08,side_sign*(side+r.appendage_span)});
   }
  }
  break;
 }
 default:
  out.status={CreatureError::UnsupportedKind,"unknown creature kind"}; return out;
 }
 if(out.rig.joints.size()>128U) {
  out.rig.joints.clear();
  out.status={CreatureError::JointLimit,"generated creature exceeds 128-joint limit"}; return out;
 }
 if(!validate_creature_rig(out.rig)) {
  out.rig.joints.clear();
  out.status={CreatureError::InvalidSegments,"generated creature hierarchy failed validation"}; return out;
 }
 return out;
}
} // namespace mtbx::character
