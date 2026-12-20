// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#include "mtb_fighting_ragdoll.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <vector>
namespace f=mtb::fighting::advanced;
namespace r=f::ragdoll;
namespace {
int failures=0;
void check(bool ok,const char*msg){if(!ok){++failures;std::cerr<<"FAIL "<<msg<<'\n';}}
bool near(float a,float b,float e=.001f){return std::abs(a-b)<=e;}
r::Rig rig(std::uint64_t revision=1){r::Rig x{};x.revision=revision;x.count=1;x.bones[0].radius=.05f;return x;}
r::Pose pose(r::Position position,r::Rotation q={}){r::Pose p{};p.count=1;p.bones[0]={position,q};return p;}
r::PairConstraints two_anchors(){
 r::PairConstraints p{};p.count=2;
 p.anchors[0].local_a={.25f,.1f,0};p.anchors[0].local_b={-.25f,.1f,0};
 p.anchors[1].local_a={.25f,-.1f,0};p.anchors[1].local_b={-.25f,-.1f,0};
 return p;
}
}
int main(){
 {
  // Unequal masses: free horizontal COM remains unchanged; both bodies move.
  auto ra=rig(),rb=rig(2);rb.bones[0].inverse_mass=3;
  ra.bones[0].inverse_inertia=0;rb.bones[0].inverse_inertia=0;
  const auto pa=pose({0,2,0}),pb=pose({.6f,2,0});
  r::State a{},b{};check(r::activate(ra,pa,{},a)&&r::activate(rb,pb,{},b),"mass rig activation");
  const auto anchors=two_anchors();
  auto ca=a,cb=b;
  for(int tick=0;tick<30;++tick){
   check(r::step_pair(ra,pa,{},a,rb,pb,{},b,anchors),"paired tick");
   check(r::step_pair(ra,pa,{},ca,rb,pb,{},cb,anchors),"paired replay tick");
   check(a==ca&&b==cb,"same-build pair snapshot replay");
  }
  const auto ax=a.bodies[0].transform.position.x,bx=b.bodies[0].transform.position.x;
  check(ax>0&&bx<.6f&&near(bx-ax,.5f,.003f),"two anchors converge");
  check(near(ax+bx/3,.2f,.002f),"mass weighted position conservation");
  const auto olda=a,oldb=b;auto bad=anchors;bad.count=5;
  check(!r::step_pair(ra,pa,{},a,rb,pb,{},b,bad)&&a==olda&&b==oldb,"capacity rejects atomically");
  bad=anchors;bad.anchors[1]=bad.anchors[0];
  check(!r::step_pair(ra,pa,{},a,rb,pb,{},b,bad)&&a==olda&&b==oldb,"duplicate anchors rejected");
  bad=anchors;bad.anchors[0].bone_b=24;
  check(!r::step_pair(ra,pa,{},a,rb,pb,{},b,bad)&&a==olda&&b==oldb,"invalid index rejected");
  bad=anchors;bad.anchors[0].local_a.x=std::numeric_limits<float>::quiet_NaN();
  check(!r::step_pair(ra,pa,{},a,rb,pb,{},b,bad)&&a==olda&&b==oldb,"nonfinite anchor rejected");
  check(!r::step_pair(ra,pa,{},a,ra,pa,{},a,anchors)&&a==olda,"alias rejected");
  check(!r::step_pair(ra,pa,{0,0},a,rb,pb,{0,1},b,anchors)&&a==olda&&b==oldb,"different floor rejected");
 }
 {
  auto ra=rig(),rb=rig(2);ra.bones[0].inverse_mass=0;ra.bones[0].inverse_inertia=0;
  const auto pa=pose({0,2,0}),pb=pose({.5f,2,0},{.9659258f,0,0,.258819f});
  r::State a{},b{};
  check(r::activate(ra,pa,{},a)&&r::activate(rb,pb,{},b),"angular pair activation");
  for(int i=0;i<60;++i)check(r::step_pair(ra,pa,{},a,rb,pb,{},b,two_anchors()),"angular anchor tick");
  check(a.bodies[0].transform==pa.bones[0],"kinematic anchor stays fixed");
  check(near(b.bodies[0].transform.position.x,.5f,.01f)&&std::abs(b.bodies[0].transform.rotation.z)<.025f,"two off-centre anchors correct rotation");
 }
 {
  auto ra=rig(),rb=rig(2);ra.bones[0].inverse_mass=0;ra.bones[0].inverse_inertia=0;
  const auto pa=pose({0,2,0}),pb=pose({0,2,0},{0,0,1,0});
  r::State a{},b{};check(r::activate(ra,pa,{},a)&&r::activate(rb,pb,{},b),"cross-rig hinge");
  r::PairConstraints pair{};pair.count=1;auto&anchor=pair.anchors[0];
  anchor.suppress_contact=true;anchor.limit_rotation=true;
  anchor.swing_limit=0;anchor.twist_min=-.2f;anchor.twist_max=.2f;
  for(int i=0;i<20;++i)check(r::step_pair(ra,pa,{},a,rb,pb,{},b,pair),"cross-rig angular projection");
  check(std::abs(b.bodies[0].transform.rotation.y)<=std::sin(.1f)+.01f,"relative twist clamp");
  check(near(b.bodies[0].transform.position.x,0)&&near(b.bodies[0].transform.position.y,2),"intentional bone-pair contact suppression");
  auto bad=pair;bad.anchors[0].twist_min=1;bad.anchors[0].twist_max=-1;
  check(!r::valid(ra,rb,bad),"reversed twist bounds rejected");
 }
 {
  // Coincident, parallel capsules: deterministically choose a transverse
  // separating direction rather than sliding along the overlapping segment.
  auto ra=rig(),rb=rig(2);
  for(auto*x:{&ra,&rb}){x->bones[0].capsule_half_length=.4f;x->bones[0].capsule_axis={1,0,0};x->bones[0].inverse_inertia=0;}
  ra.bones[0].inverse_mass=0;
  const auto pa=pose({0,2,0}),pb=pa;
  r::State a{},b{};
  check(r::activate(ra,pa,{},a)&&r::activate(rb,pb,{},b),"parallel capsule activation");
  check(r::step_pair(ra,pa,{},a,rb,pb,{},b,{}),"parallel coincident capsule separation");
  const auto q=b.bodies[0].transform.position;
  check(std::sqrt(q.z*q.z+(q.y-2)*(q.y-2))>=.099f,"capsule transverse separation");
  check(a.bodies[0].transform==pa.bones[0],"pinned capsule unchanged");
  // Segment crossing and degenerate sphere/capsule path.
  rb.bones[0].capsule_axis={0,0,1};
  check(r::activate(rb,pb,{},b)&&r::step_pair(ra,pa,{},a,rb,pb,{},b,{}),"crossing capsules");
  check(std::abs(b.bodies[0].transform.position.y-2)>=.099f,"crossed segment clearance");
  rb.bones[0].capsule_half_length=0;
  check(r::activate(rb,pb,{},b)&&r::step_pair(ra,pa,{},a,rb,pb,{},b,{}),"sphere-capsule degenerate path");
  const auto sphere=b.bodies[0].transform.position;
  check(std::sqrt(sphere.z*sphere.z+(sphere.y-2)*(sphere.y-2))>=.099f,"sphere-capsule clearance");
 }
 {
  auto rr=rig();rr.bones[0].capsule_half_length=.4f;rr.bones[0].inverse_inertia=0;
  auto pp=pose({0,.45f,0});r::State s{};
  check(r::activate(rr,pp,{},s),"vertical capsule resting");
  for(int i=0;i<35;++i)check(r::step(rr,pp,{},s),"capsule floor");
  check(s.asleep&&near(s.bodies[0].transform.position.y,.45f),"vertical extent and sleep");
  check(r::step(rr,pp,{0,-1},s)&&!s.asleep,"capsule removed floor wakes");
  pp=pose({0,.05f,0},{.70710678f,0,0,.70710678f});
  check(r::activate(rr,pp,{},s)&&r::step(rr,pp,{},s),"horizontal capsule floor");
  check(near(s.bodies[0].transform.position.y,.05f,.001f),"orientation-dependent floor extent");
  auto bad=rr;bad.bones[0].capsule_half_length=-1;
  check(!r::valid(bad),"negative capsule length rejected");
  bad=rr;bad.bones[0].capsule_axis={};
  check(!r::valid(bad),"zero capsule axis rejected");
 }
 {
  auto ra=rig(),rb=rig(2);rb.bones[0].inverse_mass=2;
  const auto pa=pose({0,2,0}),pb=pose({.5f,2,0});
  r::State a{},b{};check(r::activate(ra,pa,{},a)&&r::activate(rb,pb,{},b),"impulse activation");
  auto anchor=two_anchors().anchors[0];
  check(r::apply_pair_impulse(ra,a,rb,b,anchor,{2,0,0}),"opposite impulses");
  check(near(a.bodies[0].velocity.x,-2)&&near(b.bodies[0].velocity.x,4),"mass-scaled equal opposite momentum");
  check(near(a.bodies[0].angular_velocity.z,.2f)&&near(b.bodies[0].angular_velocity.z,-.2f),"off-centre angular impulses");
  const auto sa=a,sb=b;
  check(!r::apply_pair_impulse(ra,a,rb,b,anchor,{1000,0,0})&&a==sa&&b==sb,"cap rejection preserves both states");
  anchor.local_b={0,0,0};
  check(!r::apply_pair_impulse(ra,a,rb,b,anchor,{1,0,0})&&a==sa&&b==sb,"separated contact rejects force couple");
 }
 {
  auto world=std::make_unique<f::World>(),scratch=std::make_unique<f::World>(),replay=std::make_unique<f::World>();
  f::Id attacker,defender;
  check(world->create(1,f::Mode::ThreeD,attacker)==f::Result::Ok&&world->create(2,f::Mode::ThreeD,defender)==f::Result::Ok,"world pair creation");
  check(world->set_position(defender,{500,0,0})==f::Result::Ok,"world defender");
  auto ra=rig(),rb=rig(2);
  const auto pa=pose({0,1,0}),pb=pose({.5f,1,0});
  r::Presentation a{},b{};
  check(r::bind(*world,attacker,ra,pa,.001f,a)&&r::bind(*world,defender,rb,pb,.001f,b),"presentations bound");
  f::GrappleDesc desc{};desc.startup_ticks=2;desc.controlled_ticks=3;desc.tech_ticks=0;
  check(world->begin_grapple(attacker,defender,desc)==f::Result::Ok,"authoritative grapple");
  const auto anchors=two_anchors();
  check(world->tick_with_workspace(*scratch)==f::Result::Ok,"first held tick");
  auto checksum=world->checksum();
  check(r::advance_grapple_pair(*world,ra,pa,{.5f,0},a,rb,pb,{.5f,0},b,anchors),"joint presentation update");
  check(a.held_pair&&b.held_pair&&world->checksum()==checksum,"read-only pair binding");
  check(!r::advance_grapple_pair(*world,ra,pa,{},a,rb,pb,{},b,anchors),"duplicate frame rejected");
  std::vector<std::uint8_t> bytes;
  check(world->save(bytes)==f::Result::Ok&&replay->load(bytes)==f::Result::Ok,"active pair checkpoint");
  auto ca=a,cb=b;
  for(int tick=2;tick<5;++tick){
   check(world->tick_with_workspace(*scratch)==f::Result::Ok&&replay->tick_with_workspace(*scratch)==f::Result::Ok,"held replay tick");
   check(!r::advance(*world,ra,pa,.001f,a),"single update refused while held");
   check(!r::advance_grapple_pair(*world,rb,pb,{},b,ra,pa,{},a,anchors),"reversed owner rejected");
   check(r::advance_grapple_pair(*world,ra,pa,{.5f,0},a,rb,pb,{.5f,0},b,anchors)&&
         r::advance_grapple_pair(*replay,ra,pa,{.5f,0},ca,rb,pb,{.5f,0},cb,anchors),"held pair resimulate");
   check(a.physics==ca.physics&&b.physics==cb.physics&&world->checksum()==replay->checksum(),"held world/pose checkpoint parity");
  }
  const auto held=b.physics.bodies[0].transform;
  check(world->tick_with_workspace(*scratch)==f::Result::Ok&&replay->tick_with_workspace(*scratch)==f::Result::Ok,"release frame");
  check(!r::advance_grapple_pair(*world,ra,pa,{},a,rb,pb,{},b,anchors),"ended pair rejected");
  check(r::advance(*world,ra,pa,.001f,a)&&r::advance(*world,rb,pb,.001f,b)&&
        r::advance(*replay,ra,pa,.001f,ca)&&r::advance(*replay,rb,pb,.001f,cb),"single release handoff");
  f::Fighter defender_view{};check(world->get(defender,defender_view),"release fighter");
  check(!a.held_pair&&!b.held_pair&&b.physics.bodies[0].transform==held,"release keeps captured skeletal pose");
  check(near(b.physics.bodies[0].velocity.x,float(defender_view.velocity.x)*.12f)&&near(b.physics.bodies[0].velocity.y,float(defender_view.velocity.y)*.12f),"one authoritative velocity handoff");
  check(b.physics==cb.physics&&a.physics==ca.physics,"release replay parity");
  check(!r::advance(*world,rb,pb,.001f,b),"duplicate release frame rejected");
 }
 {
  // Fixed-capacity maximum pair fixture (48 bodies). No real game rig claims.
  auto ra=rig(),rb=rig(2);ra.count=rb.count=static_cast<std::uint8_t>(r::MaxBones);
  r::Pose pa{},pb{};pa.count=ra.count;pb.count=rb.count;
  for(std::size_t i=0;i<r::MaxBones;++i){
   for(auto*rr:{&ra,&rb}){
    auto&bone=rr->bones[i];bone.parent=i?static_cast<std::uint8_t>(i-1):r::NoParent;
    bone.radius=.03f;bone.capsule_half_length=.06f;bone.rest_length=.25f;
   }
   pa.bones[i].position={0,.6f+float(i)*.25f,0};
   pb.bones[i].position={.5f,.6f+float(i)*.25f,0};
  }
  r::State a{},b{};check(r::activate(ra,pa,{},a)&&r::activate(rb,pb,{},b),"48-body capacity activation");
  r::PairConstraints pair{};pair.count=4;
  for(std::size_t i=0;i<pair.count;++i){
   auto&anchor=pair.anchors[i];anchor.bone_a=anchor.bone_b=static_cast<std::uint8_t>(i*7);
   anchor.local_a={.25f,0,0};anchor.local_b={-.25f,0,0};anchor.compliance=.000001f;
  }
  auto ca=a,cb=b;
  for(int tick=0;tick<60;++tick){
   check(r::step_pair(ra,pa,{.2f,0},a,rb,pb,{.2f,0},b,pair),"48-body four-anchor step");
   check(r::step_pair(ra,pa,{.2f,0},ca,rb,pb,{.2f,0},cb,pair)&&a==ca&&b==cb,"48-body reproducibility");
  }
  check(r::valid(ra,a)&&r::valid(rb,b),"maximum capacity valid");
 }
 {
  auto world=std::make_unique<f::World>(),scratch=std::make_unique<f::World>();
  f::Id a_id,b_id;
  check(world->create(1,f::Mode::TwoD,a_id)==f::Result::Ok&&world->create(2,f::Mode::TwoD,b_id)==f::Result::Ok,"tech pair fighters");
  check(world->set_position(b_id,{500,0,0})==f::Result::Ok,"tech pair position");
  auto ra=rig(),rb=rig(2);const auto pa=pose({0,1,0}),pb=pose({.5f,1,0});
  r::Presentation a{},b{};
  check(r::bind(*world,a_id,ra,pa,.001f,a)&&r::bind(*world,b_id,rb,pb,.001f,b),"tech pair bind");
  f::GrappleDesc desc{};desc.startup_ticks=3;desc.controlled_ticks=4;desc.tech_ticks=3;
  check(world->begin_grapple(a_id,b_id,desc)==f::Result::Ok&&world->tick_with_workspace(*scratch)==f::Result::Ok,"tech pair first hold");
  const auto anchors=two_anchors();
  check(r::advance_grapple_pair(*world,ra,pa,{},a,rb,pb,{},b,anchors),"tech pair solve");
  check(world->submit(b_id,2,{0,0,f::BtnTech})==f::Result::Ok&&world->tick_with_workspace(*scratch)==f::Result::Ok,"tech breaks world pair");
  check(!r::advance_grapple_pair(*world,ra,pa,{},a,rb,pb,{},b,anchors),"teched pair rejected");
  check(r::advance(*world,ra,pa,.001f,a)&&r::advance(*world,rb,pb,.001f,b)&&!b.held_pair&&b.blend<1,"tech goes to recovery blend");
  f::Fighter victim{};check(world->get(b_id,victim)&&victim.health==10000,"tech no throw damage");
 }
 std::cout<<"paired ragdoll/capsule failures="<<failures<<'\n';
 return failures?1:0;
}
