// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#include "mtb_fighting_ragdoll.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <memory>
#include <vector>
namespace a=mtb::fighting::advanced;
namespace r=a::ragdoll;
namespace {
int errors=0;
void check(bool ok,const char* msg){if(!ok){++errors;std::cerr<<"FAIL "<<msg<<'\n';}}
float distance(r::Position a,r::Position b){return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+(a.z-b.z)*(a.z-b.z));}
r::Rig rig(std::uint8_t n){
 r::Rig out{};out.revision=1;out.count=n;
 for(std::uint8_t i=1;i<n;++i)out.bones[i].parent=static_cast<std::uint8_t>(i-1);
 return out;
}
r::Pose pose(std::uint8_t n){
 r::Pose out{};out.count=n;
 for(std::uint8_t i=0;i<n;++i)out.bones[i].position={0,.4f+float(i)*.25f,0};
 return out;
}
}
int main(){
 {
  const auto rr=rig(5);auto pp=pose(5);r::State s{};
  check(r::valid(rr,pp),"rig pose validation");
  pp.bones[2].position=pp.bones[1].position; // coincident pair must separate deterministically
  check(r::activate(rr,pp,{1,0,.5f},s),"activate stretched rig");
  auto copied=s;
  check(r::kick(rr,s,4,{.2f,1,.5f},{1,2,3})&&r::kick(rr,copied,4,{.2f,1,.5f},{1,2,3}),"kick both snapshots");
  for(int tick=0;tick<360;++tick){
   if(!r::step(rr,pp,{0,0},s)||!r::step(rr,pp,{0,0},copied)){check(false,"finite articulated stepping");break;}
   check(s==copied,"exact in-process presentation replay");
   for(std::size_t i=0;i<rr.count;++i){
    check(s.bodies[i].transform.position.y>=rr.bones[i].radius-.0001f,"floor sphere contact");
    if(tick>20&&i)check(std::abs(distance(s.bodies[i-1].transform.position,s.bodies[i].transform.position)-.25f)<.035f,"distance chain stable");
   }
  }
  auto invalid=rr;invalid.bones[2].parent=2;check(!r::valid(invalid),"reject cyclic rig");
  invalid=rr;invalid.bones[1].compliance=-1;check(!r::valid(invalid),"reject negative compliance");
  const auto before=s;
  auto bad=pp;bad.bones[0].position.x=std::numeric_limits<float>::quiet_NaN();
  check(!r::step(rr,bad,{0,0},s)&&s==before,"nonfinite target rejected transactionally");
  check(!r::step(rr,pp,{std::numeric_limits<float>::infinity(),0},s)&&s==before,"bad drive rejected transactionally");
  invalid=rr;invalid.revision=2;check(!r::step(invalid,pp,{0,0},s)&&s==before,"rig revision mismatch rejected");
  r::Pose mixed{};check(r::mix_pose(rr,pp,s,0,mixed)&&mixed.bones==pp.bones,"blend zero");
  check(r::mix_pose(rr,pp,s,1,mixed)&&distance(mixed.bones[3].position,s.bodies[3].transform.position)<.00001f,"blend one");
 }
 {
  auto rr=rig(2);auto pp=pose(2);
  rr.bones[0].inverse_inertia=0;rr.bones[0].inverse_mass=0;
  rr.bones[1].swing_limit=0;rr.bones[1].twist_min=-.3f;rr.bones[1].twist_max=.3f;
  // A 180-degree swing is the singular case in the input reference.
  pp.bones[1].rotation={0,1,0,0};r::State s{};
  check(r::activate(rr,pp,{},s),"hinge activation");
  for(int i=0;i<20;++i)check(r::step(rr,pp,{0,0},s),"hinge projection");
  auto q=s.bodies[1].transform.rotation;
  check(std::abs(q.x)<.01f&&std::abs(q.z)<.01f&&std::abs(q.y)<=std::sin(.15f)+.01f,"swing/twist hinge limits");
  // Exercise a 180 degree twist as well, in an anchored parent frame.
  pp.bones[1].rotation={0,0,1,0};
  check(r::activate(rr,pp,{},s),"twist activation");
  for(int i=0;i<20;++i)check(r::step(rr,pp,{0,0},s),"twist projection");
  q=s.bodies[1].transform.rotation;
  check(std::abs(q.y)<=std::sin(.15f)+.01f,"twist limit reached");
 }
 {
  const auto rr=rig(1);auto pp=pose(1);pp.bones[0].position.y=rr.bones[0].radius;
  r::State s{};check(r::activate(rr,pp,{},s),"floor body activation");
  for(int i=0;i<40;++i)check(r::step(rr,pp,{0,0},s),"rest tick");
  check(s.asleep&&s.quiet_ticks==30,"consecutive quiet ticks sleep");
  const auto asleep=s;
  auto lowered=s;check(r::step(rr,pp,{0,-.5f},lowered)&&!lowered.asleep,"floor removal wakes ragdoll");
  check(r::step(rr,pp,{0,0},s)&&s==asleep,"sleep stable");
  check(r::kick(rr,s,0,{0,2,0},{0,0,1})&&!s.asleep,"impulse wakes");
  check(r::step(rr,pp,{0,0},s)&&s.bodies[0].transform.position.y>rr.bones[0].radius,"wake moves body");
 }
 {
  // Two nonadjacent spheres initially overlap; children have rigid rods to pinned root.
  auto rr=rig(3);auto pp=pose(3);
  rr.bones[2].parent=0;rr.bones[0].inverse_mass=0;
  pp.bones[2].position=pp.bones[1].position;r::State s{};
  check(r::activate(rr,pp,{},s),"self-contact activation");
  for(int i=0;i<8;++i)check(r::step(rr,pp,{0,0},s),"self-contact step");
  check(distance(s.bodies[1].transform.position,s.bodies[2].transform.position)>.14f,"nonadjacent self-contact separates");
 }
 {
  auto w=std::make_unique<a::World>(),scratch=std::make_unique<a::World>(),replay=std::make_unique<a::World>();
  a::Id attacker,defender;check(w->create(1,a::Mode::ThreeD,attacker)==a::Result::Ok&&w->create(2,a::Mode::ThreeD,defender)==a::Result::Ok,"bridge world");
  check(w->set_position(defender,{500,0,0})==a::Result::Ok,"bridge defender");
  const auto rr=rig(3);const auto pp=pose(3);r::Presentation state{};
  check(r::bind(*w,defender,rr,pp,.001f,state)&&!state.active,"bind live fighter");
  a::GrappleDesc desc{};desc.startup_ticks=1;desc.controlled_ticks=2;desc.tech_ticks=0;desc.recovery_ticks=6;
  check(w->begin_grapple(attacker,defender,desc)==a::Result::Ok,"bridge grapple");
  for(int tick=1;tick<=3;++tick){
   check(w->tick_with_workspace(*scratch)==a::Result::Ok,"bridge authoritative tick");
   const auto before=w->checksum();
   check(r::advance(*w,rr,pp,.001f,state),"bridge post-tick update");
   check(w->checksum()==before,"presentation cannot modify World");
   check(!r::advance(*w,rr,pp,.001f,state),"duplicate tick rejected");
   check(state.active==(tick==3),"only released throw activates ragdoll");
  }
  check(state.physics.bodies[0].velocity.x>0&&state.physics.bodies[0].velocity.y>0,"release velocity handoff");
  std::vector<std::uint8_t> bytes;
  check(w->save(bytes)==a::Result::Ok&&replay->load(bytes)==a::Result::Ok,"authority checkpoint");
  auto restored=state;
  for(int tick=0;tick<40;++tick){
   check(w->tick_with_workspace(*scratch)==a::Result::Ok&&replay->tick_with_workspace(*scratch)==a::Result::Ok,"advance both worlds");
   check(r::advance(*w,rr,pp,.001f,state)&&r::advance(*replay,rr,pp,.001f,restored),"advance both presentation states");
   check(state.physics==restored.physics&&state.blend==restored.blend&&state.active==restored.active&&w->checksum()==replay->checksum(),"authority/presentation rollback parity");
  }
  check(!state.active&&state.blend==0,"get-up presentation returns to animation");
  r::Pose rendered{};check(r::sample(rr,pp,state,rendered)&&rendered.bones==pp.bones,"inactive samples animation");
  check(w->remove(defender)==a::Result::Ok&&w->tick_with_workspace(*scratch)==a::Result::Ok&&!r::advance(*w,rr,pp,.001f,state),"removed generation invalidates presentation binding");
 }
 {
  auto w=std::make_unique<a::World>(),scratch=std::make_unique<a::World>();
  a::Id attacker,defender;
  check(w->create(1,a::Mode::TwoD,attacker)==a::Result::Ok&&w->create(2,a::Mode::TwoD,defender)==a::Result::Ok,"hitstop fighters");
  check(w->set_position(defender,{500,0,0})==a::Result::Ok,"hitstop defender");
  a::Move strike{};strike.button=a::BtnLight;strike.active=4;strike.damage=10000;strike.hitStop=3;
  check(w->define_move(attacker,strike)==a::Result::Ok&&w->submit(attacker,1,{0,0,a::BtnLight})==a::Result::Ok,"hitstop strike");
  const auto rr=rig(1);const auto pp=pose(1);r::Presentation state{};
  check(r::bind(*w,defender,rr,pp,.001f,state),"hitstop bind");
  check(w->tick_with_workspace(*scratch)==a::Result::Ok&&r::advance(*w,rr,pp,.001f,state)&&state.active&&state.hitstop==3,"KO activates ragdoll and latches hitstop");
  const auto frozen=state.physics;
  for(int i=0;i<3;++i){
   check(w->tick_with_workspace(*scratch)==a::Result::Ok&&r::advance(*w,rr,pp,.001f,state),"world advances while hitstop active");
   check(state.physics==frozen,"presentation physics frozen for all hitstop ticks");
  }
  check(w->tick_with_workspace(*scratch)==a::Result::Ok&&r::advance(*w,rr,pp,.001f,state)&&!(state.physics==frozen),"physics resumes after hitstop");
 }
 std::cout<<"ragdoll presentation failures="<<errors<<'\n';
 return errors?1:0;
}
