// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#include "mtb_fighting_engine.hpp"
#include <algorithm>
#include <iostream>
#include <memory>
#include <vector>
using namespace mtb::fighting::advanced;
namespace {
int errors=0;
void check(bool ok,const char*msg){if(!ok){++errors;std::cerr<<"FAIL "<<msg<<'\n';}}
std::size_t events(const World&w,EventType type){return static_cast<std::size_t>(std::count_if(w.events().begin(),w.events().end(),[type](const Event&e){return e.type==type;}));}
void sign(std::vector<std::uint8_t>&bytes){
 std::uint64_t h=14695981039346656037ULL;
 for(std::size_t i=0;i<bytes.size()-8;++i){h^=bytes[i];h*=1099511628211ULL;}
 for(unsigned i=0;i<8;++i)bytes[bytes.size()-8+i]=static_cast<std::uint8_t>(h>>(i*8));
}
struct Collision {bool refuse=false,block=false;Vec3 old{};};
bool resolve(void* ptr,Id,Vec3 desired,Vec3*actual)noexcept{
 auto&c=*static_cast<Collision*>(ptr);
 if(c.refuse)return false;
 *actual=c.block?c.old:desired;return true;
}
struct Fixture {
 std::unique_ptr<World>w=std::make_unique<World>(),scratch=std::make_unique<World>();
 Id a,b,c,d;
 explicit Fixture(Mode mode){
  check(w->create(1,mode,a)==Result::Ok,"create attacker");
  check(w->create(2,mode,b)==Result::Ok,"create defender");
  check(w->create(3,mode,c)==Result::Ok,"create third fighter");
  check(w->create(4,mode,d)==Result::Ok,"create fourth fighter");
  check(w->set_position(b,{1000,0,0})==Result::Ok,"position defender");
  check(w->set_position(c,{5000,0,0})==Result::Ok,"position third");
  check(w->set_position(d,{5200,0,0})==Result::Ok,"position fourth");
 }
 Fighter fighter(Id id){Fighter f{};check(w->get(id,f),"get fighter");return f;}
 bool tick(){return w->tick_with_workspace(*scratch)==Result::Ok;}
};
}
int main(){
 static_assert(SimulationHz==120);
 for(auto mode:{Mode::TwoD,Mode::TwoPointFiveD,Mode::ThreeD}){
  Fixture f(mode);GrappleDesc desc{};desc.tech_ticks=3;desc.startup_ticks=2;desc.controlled_ticks=4;
  desc.correction_per_substep=40;desc.local_offset={500,0,mode==Mode::TwoD?0:100};
  auto&w=*f.w;
  check(w.begin_grapple(f.a,f.a,desc)==Result::Invalid,"reject self");
  check(w.begin_grapple(f.a,{f.b.slot,f.b.generation+1},desc)==Result::Invalid,"reject stale generation");
  check(w.begin_grapple(f.a,f.c,desc)==Result::Rejected,"reject out of reach");
  check(w.begin_grapple(f.a,f.b,desc)==Result::Ok,"start pair");
  check(w.begin_grapple(f.b,f.a,desc)==Result::Rejected,"prevent overlapping pair");
  check(w.begin_grapple(f.c,f.d,desc)==Result::Ok,"independent pair");
  check(w.set_position(f.b,{0,0,0})==Result::Rejected,"prevent external root writer");
  check(w.transition(f.a,State::Idle)==Result::Rejected,"attacker lock");
  check(w.transition(f.b,State::Idle)==Result::Rejected,"defender lock");
  check(w.damage(f.a,f.b,100)==Result::Rejected,"no external damage by locked attacker");
  check(f.tick(),"tick 1");
  GrappleState g{};
  check(w.grapple(f.b,g)&&g.elapsed==1,"exactly one elapsed tick after four substeps");
  check(f.fighter(f.b).position.x==840,"per-substep correction capped");
  check(f.fighter(f.a).state==State::Grab&&f.fighter(f.b).stateTimer==5,"startup phase");
  std::vector<std::uint8_t> saved;
  check(w.save(saved)==Result::Ok,"save active pairs");
  auto restored=std::make_unique<World>();
  check(restored->load(saved)==Result::Ok&&restored->checksum()==w.checksum(),"active rollback round trip");
  for(int t=2;t<=6;++t){
   check(f.tick(),"advance grapple");
   check(restored->tick_with_workspace(*f.scratch)==Result::Ok,"advance restored grapple");
   check(restored->checksum()==w.checksum(),"per-tick rollback parity");
   if(t==2)check(f.fighter(f.a).state==State::Throw,"controlled throw phase");
   if(t<6)check(w.grapple(f.a,g)&&g.elapsed==t,"timer not consumed by substeps");
  }
  check(!w.grapple(f.a,g)&&!w.grapple(f.b,g),"release clears owners");
  auto df=f.fighter(f.b);
  check(df.health==9900&&df.state==State::Knockdown&&df.velocity==desc.release_velocity,"single damage and impulse handoff");
  check(events(w,EventType::GrappleReleased)==2,"one release event per pair");
  check(f.tick(),"post release tick");
  df=f.fighter(f.b);
  check(df.position.x>500&&df.position.y>0&&df.health==9900,"release velocity actually integrated");
  check(events(w,EventType::GrappleReleased)==2,"no duplicate throw");
 }
 {
  Fixture f(Mode::TwoD);auto&w=*f.w;GrappleDesc d{};d.startup_ticks=0;d.controlled_ticks=2;d.tech_ticks=0;
  check(w.set_position(f.b,{-500,0,0})==Result::Ok,"left side defender");
  check(w.begin_grapple(f.a,f.b,d)==Result::Ok&&f.tick()&&f.tick(),"mirrored throw");
  check(f.fighter(f.b).position.x==-500&&f.fighter(f.b).velocity.x==-d.release_velocity.x,"relative facing mirrored");
 }
 {
  Fixture f(Mode::TwoD);auto&w=*f.w;GrappleDesc d{};
  check(w.begin_grapple(f.a,f.b,d)==Result::Ok,"tech begin");
  check(w.submit(f.b,1,{0,0,BtnTech})==Result::Ok&&f.tick(),"tech input at tick");
  GrappleState g{};check(!w.grapple(f.a,g)&&events(w,EventType::GrappleTeched)==1&&f.fighter(f.b).health==10000,"tech single break/no damage");
  for(int i=0;i<20;++i)check(f.tick(),"recovery tick");
  // Fresh pair while previous Tech remains held on the eligible input history.
  check(w.submit(f.b,w.frame(),{0,0,BtnTech})==Result::Ok,"hold tech across new pair");
  check(w.begin_grapple(f.a,f.b,d)==Result::Ok&&f.tick(),"held tech not a fresh edge");
  check(w.grapple(f.a,g)&&g.elapsed==1,"held tech cannot break");
  check(w.submit(f.b,w.frame()+1,{})==Result::Ok&&f.tick(),"rearm tech");
  check(w.submit(f.b,w.frame()+1,{0,0,BtnTech})==Result::Ok&&f.tick(),"fresh tech edge");
  check(!w.grapple(f.a,g)&&events(w,EventType::GrappleTeched)==2,"fresh edge breaks");
 }
 {
  Fixture f(Mode::TwoD);auto&w=*f.w;GrappleDesc d{};d.tech_ticks=1;
  check(w.begin_grapple(f.a,f.b,d)==Result::Ok&&f.tick(),"one tick tech window");
  check(w.submit(f.b,2,{0,0,BtnTech})==Result::Ok&&f.tick(),"late tech");
  GrappleState g{};check(w.grapple(f.a,g)&&g.elapsed==2,"late tech cannot break");
  Collision col{true,false,{}};w.set_collision_provider({&col,resolve});
  const auto old=w.checksum();check(w.tick_with_workspace(*f.scratch)==Result::Rejected&&w.checksum()==old,"provider refusal is atomic");
  w.set_collision_provider({});
  check(w.remove(f.b)==Result::Ok&&!w.grapple(f.a,g),"remove clears pair");
  Id replacement{};check(w.create(2,Mode::TwoD,replacement)==Result::Ok&&replacement.slot==f.b.slot&&replacement.generation!=f.b.generation,"slot reuse generation");
  check(!w.grapple(replacement,g),"replacement never inherits grapple");
 }
 {
  Fixture f(Mode::TwoD);auto&w=*f.w;GrappleDesc d{};d.startup_ticks=0;d.controlled_ticks=2;d.tech_ticks=0;
  check(w.begin_grapple(f.a,f.b,d)==Result::Ok,"blocked anchor begin");
  // Collision resolver holds the target at its initial position.
  Collision col{false,true,{1000,0,0}};w.set_collision_provider({&col,resolve});
  // Other live fighters' collision calls are also handled by this test provider.
  check(f.tick()&&f.tick(),"blocked anchor ticks");
  GrappleState g{};check(!w.grapple(f.a,g)&&f.fighter(f.b).health==10000&&events(w,EventType::GrappleInterrupted)==1,"blocked anchor interrupts without teleport or damage");
 }
 {
  Fixture f(Mode::ThreeD);auto&w=*f.w;GrappleDesc d{};
  check(w.begin_grapple(f.a,f.b,d)==Result::Ok,"interrupt by outside hit");
  check(w.damage(f.c,f.a,100)==Result::Ok,"third party hit");
  GrappleState g{};check(!w.grapple(f.b,g)&&f.fighter(f.b).state==State::Recovery,"outside hit releases defender");
 }
 {
  Fixture f(Mode::ThreeD);auto&w=*f.w;GrappleDesc d{};
  check(w.begin_grapple(f.a,f.b,d)==Result::Ok,"KO teardown pair begin");
  check(w.set_health(f.b,0)==Result::Ok,"KO health");
  GrappleState g{};check(!w.grapple(f.a,g)&&f.fighter(f.b).state==State::Knockout,"KO clears ownership");
 }
 {
  // No active record: schema 2 compatibility (zero events, one live slot).
  auto w=std::make_unique<World>();Id id{};
  check(w->create(1,Mode::TwoD,id)==Result::Ok,"legacy create");
  std::vector<std::uint8_t> bytes;check(w->save(bytes)==Result::Ok,"save schema3");
  const auto canonical=w->checksum();
  bytes[4]=2;bytes.erase(bytes.end()-13);sign(bytes);
  check(w->load(bytes)==Result::Ok&&w->checksum()==canonical,"load legacy MBT2, canonicalize schema3");
 }
 {
  Fixture f(Mode::TwoD);auto&w=*f.w;GrappleDesc d{};
  check(w.begin_grapple(f.a,f.b,d)==Result::Ok,"corrupt pair test start");
  std::vector<std::uint8_t> bytes;check(w.save(bytes)==Result::Ok,"corrupt pair test save");
  // 63-byte active pair record, followed by event count, one 29-byte event and hash.
  constexpr std::size_t recordBytes=63,eventBytes=29;
  const auto offset=bytes.size()-8-4-eventBytes-recordBytes;
  bytes.at(offset+12)^=1;sign(bytes); // defender generation
  const auto before=w.checksum();
  check(w.load(bytes)==Result::Corrupt&&w.checksum()==before,"checksummed stale owner rejected atomically");
 }
 std::cout<<"grapple constraint failures="<<errors<<'\n';
 return errors?1:0;
}
