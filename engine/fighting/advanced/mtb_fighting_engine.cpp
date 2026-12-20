// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#include "mtb_fighting_engine.hpp"
#include <algorithm>
#include <cstdlib>
#include <limits>
#include <memory>
namespace mtb::fighting::advanced {
namespace {
constexpr auto Imax=INT32_MAX;
bool recovery_locked(State state)noexcept{return state==State::Grappled||state==State::Knockdown||state==State::Recovery;}
std::int32_t sat(std::int64_t v,std::int32_t lo,std::int32_t hi)noexcept{return static_cast<std::int32_t>(std::clamp(v,std::int64_t(lo),std::int64_t(hi)));}
bool valid(const Move&m)noexcept{return m.button&&m.active&&m.maxHits&&m.hitInterval&&m.damage>=0&&m.staminaCost>=0&&m.meterCost>=0&&m.range>=0&&m.level<=Level::Grab&&std::uint32_t(m.startup)+m.active+m.recovery<=65535&&m.cancelFrom<=m.cancelTo&&m.cancelTo<=std::uint32_t(m.startup)+m.active+m.recovery;}
std::uint32_t duration(const GrappleDesc& d)noexcept {
 return std::uint32_t(d.startup_ticks)+d.controlled_ticks;
}
bool valid_grapple_desc(const GrappleDesc&d)noexcept{
 const auto bounded=[](Vec3 v,std::int32_t cap)noexcept{
  return std::abs(std::int64_t(v.x))<=cap&&std::abs(std::int64_t(v.y))<=cap&&std::abs(std::int64_t(v.z))<=cap;
 };
 return d.capture_range>=200&&d.capture_range<=3000&&d.correction_per_substep>0&&d.correction_per_substep<=500&&
  bounded(d.local_offset,d.capture_range)&&
  std::max({std::abs(std::int64_t(d.local_offset.x)),std::abs(std::int64_t(d.local_offset.y)),std::abs(std::int64_t(d.local_offset.z))})>=200&&
  bounded(d.release_velocity,500)&&d.release_velocity.y>=0&&d.damage>=0&&d.damage<=100000&&
  d.controlled_ticks&&duration(d)<=65535&&d.tech_ticks<=duration(d)&&d.recovery_ticks;
}
Input input_at(const InputBuffer&inputs,Frame frame)noexcept{
 for(std::size_t age=0;age<inputs.count;++age){
  const auto sample=inputs.recent(age);
  if(sample.tick>frame)continue;
  if(frame-sample.tick<=12)return sample.value;
  break;
 }
 return {};
}
struct Writer {std::vector<std::uint8_t>&b;void u(std::uint64_t v,unsigned n=8){for(unsigned i=0;i<n;++i)b.push_back(static_cast<std::uint8_t>(v>>(i*8)));}};
struct Reader {std::span<const std::uint8_t>b;std::size_t pos=0;bool ok=true;std::uint64_t u(unsigned n=8)noexcept{if(!ok||n>b.size()-pos){ok=false;return 0;}std::uint64_t v=0;for(unsigned i=0;i<n;++i)v|=std::uint64_t(b[pos++])<<(8*i);return v;}};
void vec(Writer&w,Vec3 v){w.u(static_cast<std::uint32_t>(v.x),4);w.u(static_cast<std::uint32_t>(v.y),4);w.u(static_cast<std::uint32_t>(v.z),4);}
Vec3 vec(Reader&r){auto x=r.u(4),y=r.u(4),z=r.u(4);return {static_cast<std::int32_t>(static_cast<std::uint32_t>(x)),static_cast<std::int32_t>(static_cast<std::uint32_t>(y)),static_cast<std::int32_t>(static_cast<std::uint32_t>(z))};}
void move(Writer&w,const Move&m){w.u(m.button,2);w.u(static_cast<unsigned>(m.level),1);for(auto x:{m.startup,m.active,m.recovery,m.hitStun,m.blockStun,m.hitStop,m.cancelFrom,m.cancelTo})w.u(x,2);for(auto x:{m.damage,m.staminaCost,m.meterCost})w.u(static_cast<std::uint32_t>(x),4);w.u(m.priority,1);w.u(m.maxHits,1);w.u(m.hitInterval,2);w.u(static_cast<std::uint32_t>(m.range),4);w.u(m.launcher,1);w.u(m.projectile,1);}
Move move(Reader&r){Move m;m.button=static_cast<std::uint16_t>(r.u(2));m.level=static_cast<Level>(r.u(1));std::uint16_t* fields[]={&m.startup,&m.active,&m.recovery,&m.hitStun,&m.blockStun,&m.hitStop,&m.cancelFrom,&m.cancelTo};for(auto*f:fields)*f=static_cast<std::uint16_t>(r.u(2));std::int32_t* values[]={&m.damage,&m.staminaCost,&m.meterCost};for(auto*p:values)*p=static_cast<std::int32_t>(static_cast<std::uint32_t>(r.u(4)));m.priority=static_cast<std::uint8_t>(r.u(1));m.maxHits=static_cast<std::uint8_t>(r.u(1));m.hitInterval=static_cast<std::uint16_t>(r.u(2));m.range=static_cast<std::int32_t>(static_cast<std::uint32_t>(r.u(4)));m.launcher=r.u(1)!=0;m.projectile=r.u(1)!=0;return m;}
std::uint64_t hash(std::span<const std::uint8_t>b)noexcept{std::uint64_t h=14695981039346656037ull;for(auto c:b){h^=c;h*=1099511628211ull;}return h;}
}
Result InputBuffer::push(Frame f,Input i)noexcept{if(i.x < -1||i.x>1||i.z < -1||i.z>1||(count&&f<=recent(0).tick))return Result::Invalid;ring[head]={f,i};head=(head+1)%MaxHistory;if(count<MaxHistory)++count;return Result::Ok;}
InputSample InputBuffer::recent(std::size_t n)const noexcept{return n<count?ring[(head+MaxHistory-1-n)%MaxHistory]:InputSample{};}
bool InputBuffer::sequence(std::span<const std::int8_t>s,Frame frame,std::uint32_t tolerance)const noexcept{if(s.empty()||s.size()>count)return false;std::size_t found=0;for(std::size_t i=0;i<count&&found<s.size();++i){auto v=recent(i);if(v.tick>frame)continue;if(frame-v.tick>tolerance)break;if(v.value.x==s[s.size()-1-found])++found;}return found==s.size();}
World::World(Config c)noexcept:cfg_(c){if(c.damagePercent<0||c.damagePercent>1000||c.guardDamagePercent<0||c.guardDamagePercent>1000||!c.maxCombo||!c.maxJuggle||c.stageX<1000||c.stageZ<1000)cfg_={};for(std::size_t i=0;i<MaxFighters;++i)slots_[i].f.id={static_cast<std::uint32_t>(i),1};}
const World::Slot*World::slot(Id id)const noexcept{if(id.slot>=MaxFighters)return nullptr;const auto&s=slots_[id.slot];return s.f.alive&&s.f.id==id?&s:nullptr;}
World::Slot*World::slot(Id id)noexcept{return const_cast<Slot*>(static_cast<const World*>(this)->slot(id));}
bool World::get(Id id,Fighter&out)const noexcept{auto*s=slot(id);if(!s)return false;out=s->f;return true;}
Result World::create(std::uint8_t team,Mode mode,Id&out)noexcept{if(mode>Mode::ThreeD)return Result::Invalid;for(auto&s:slots_)if(!s.f.alive&&s.f.id.generation){Id id=s.f.id;s=Slot{};s.f.id=id;s.f.alive=true;s.f.team=team;s.f.mode=mode;out=id;return Result::Ok;}return Result::Capacity;}
Result World::remove(Id id)noexcept{
 auto*s=slot(id);if(!s)return Result::Invalid;
 if(s->f.id.generation==UINT32_MAX)return Result::Overflow;
 if(auto*g=pair(id)){auto r=end_grapple(*g,EventType::GrappleInterrupted);if(r!=Result::Ok)return r;}
 s->f.alive=false;++s->f.id.generation;return Result::Ok;
}
const GrappleState* World::pair(Id id)const noexcept {
 for(const auto&g:grapples_)if(g.active&&(g.attacker==id||g.defender==id))return &g;
 return nullptr;
}
GrappleState* World::pair(Id id)noexcept {
 return const_cast<GrappleState*>(static_cast<const World*>(this)->pair(id));
}
bool World::grapple(Id id,GrappleState&out)const noexcept {
 if(const auto*g=pair(id)){out=*g;return true;}return false;
}
Result World::begin_grapple(Id attacker,Id defender,const GrappleDesc&d)noexcept{
 auto*a=slot(attacker);auto*b=slot(defender);
 if(!a||!b||attacker==defender||!valid_grapple_desc(d))return Result::Invalid;
 auto&x=a->f;auto&y=b->f;
 if(!x.health||!y.health||pair(attacker)||pair(defender)||x.mode!=y.mode||
    (!cfg_.friendlyFire&&x.team==y.team)||x.stateTimer||y.invuln||
    x.hitstop||y.hitstop||y.state==State::Dodge||y.state==State::Parry||
    (y.stateTimer&&recovery_locked(y.state)))return Result::Rejected;
 if(x.mode==Mode::TwoD&&(d.local_offset.z||d.release_velocity.z))return Result::Invalid;
 const auto dx=std::int64_t(x.position.x)-y.position.x;
 const auto dy=std::int64_t(x.position.y)-y.position.y;
 const auto dz=std::int64_t(x.position.z)-y.position.z;
 if(std::max({std::abs(dx),std::abs(dy),std::abs(dz)})>d.capture_range||
    dx*dx+dy*dy+dz*dz>std::int64_t(d.capture_range)*d.capture_range)return Result::Rejected;
 const auto facing=static_cast<std::int8_t>(dx>0?-1:dx<0?1:x.facing);
 const auto tx=std::int64_t(x.position.x)+std::int64_t(facing)*d.local_offset.x;
 const auto ty=std::int64_t(x.position.y)+d.local_offset.y;
 const auto tz=std::int64_t(x.position.z)+d.local_offset.z;
 if(tx < -cfg_.stageX||tx>cfg_.stageX||ty<0||ty>Imax||tz < -cfg_.stageZ||tz>cfg_.stageZ)return Result::Rejected;
 const auto needed=1u+(x.activeMove!=UINT32_MAX?2u:0u)+(y.activeMove!=UINT32_MAX?2u:0u);
 if(MaxEvents-eventCount_<needed)return Result::Capacity;
 // Capacity was preflighted; no provider or externally visible callback here.
 interrupt_attack(x);interrupt_attack(y);
 grapples_[attacker.slot]={attacker,defender,d,0,facing,true};
 x.facing=facing;y.facing=static_cast<std::int8_t>(-facing);
 x.state=d.startup_ticks?State::Grab:State::Throw;
 y.state=State::Grappled;
 x.stateTimer=y.stateTimer=static_cast<std::uint16_t>(duration(d));
 x.velocity={};y.velocity={};
 return emit(EventType::GrappleStarted,attacker,defender,0);
}
Result World::end_grapple(GrappleState&g,EventType reason)noexcept{
 if(!g.active)return Result::Invalid;
 auto*a=slot(g.attacker);auto*b=slot(g.defender);
 if(!a||!b)return Result::Corrupt;
 const bool released=reason==EventType::GrappleReleased;
 if(MaxEvents-eventCount_<(released?3u:1u))return Result::Capacity;
 const auto record=g;
 g={};
 auto&x=a->f;auto&y=b->f;
 for(auto*f:{&x,&y}){
  if(f->health){f->state=State::Recovery;f->stateTimer=record.desc.recovery_ticks;}
  f->velocity={};
 }
 if(released){
  Move m{};m.level=Level::Grab;m.hitStun=record.desc.recovery_ticks;
  const auto result=apply_hit(*a,*b,m,record.desc.damage);
  if(result!=Result::Ok)return result;
  // apply_hit owns damage/KO; the release owns the one-time kinematic handoff.
  if(y.health){
   y.state=State::Knockdown;y.stateTimer=record.desc.recovery_ticks;
   y.velocity=record.desc.release_velocity;
   y.velocity.x*=record.facing;
   y.grounded=y.position.y==0&&y.velocity.y==0;
  }
 }
 return emit(reason,record.attacker,record.defender,record.elapsed);
}
Result World::step_grapples(std::array<bool,MaxFighters>&paused)noexcept{
 for(auto&g:grapples_){
  if(!g.active)continue;
  auto*a=slot(g.attacker);auto*b=slot(g.defender);
  if(!a||!b)return Result::Corrupt;
  auto&x=a->f;auto&y=b->f;
  paused[x.id.slot]=paused[y.id.slot]=true;
  // Each pair consumes at most one 120 Hz tick. Tech may be accepted during
  // hitstop, but the controlled throw timer and physics remain frozen.
  const auto current=input_at(b->inputs,frame_);
  const auto previous=input_at(b->inputs,frame_-1);
  const bool frozen=x.hitstop||y.hitstop;
  if(x.hitstop)--x.hitstop;
  if(y.hitstop)--y.hitstop;
  if(g.elapsed<g.desc.tech_ticks&&(current.buttons&BtnTech)&&!(previous.buttons&BtnTech)){
   if(auto r=end_grapple(g,EventType::GrappleTeched);r!=Result::Ok)return r;
   continue;
  }
  if(frozen)continue;
  const auto tx=std::int64_t(x.position.x)+std::int64_t(g.facing)*g.desc.local_offset.x;
  const auto ty=std::int64_t(x.position.y)+g.desc.local_offset.y;
  const auto tz=std::int64_t(x.position.z)+g.desc.local_offset.z;
  if(tx < -cfg_.stageX||tx>cfg_.stageX||ty<0||ty>Imax||tz < -cfg_.stageZ||tz>cfg_.stageZ){
   if(auto r=end_grapple(g,EventType::GrappleInterrupted);r!=Result::Ok)return r;
   continue;
  }
  // Controlled root anchor, 4 deterministic bounded positional corrections.
  // Only this loop substeps; gameplay counters never do.
  const Vec3 target{static_cast<std::int32_t>(tx),static_cast<std::int32_t>(ty),static_cast<std::int32_t>(tz)};
  for(int substep=0;substep<4;++substep){
   const auto cap=g.desc.correction_per_substep;
   const auto approach=[cap](std::int32_t from,std::int32_t to)noexcept{
    return static_cast<std::int32_t>(std::int64_t(from)+std::clamp(std::int64_t(to)-from,-std::int64_t(cap),std::int64_t(cap)));
   };
   const Vec3 desired{approach(y.position.x,target.x),approach(y.position.y,target.y),approach(y.position.z,target.z)};
   Vec3 resolved=desired;
   if(physics_.resolve&&!physics_.resolve(physics_.context,y.id,desired,&resolved))return Result::Rejected;
   if(resolved.y<0||resolved.x < -cfg_.stageX||resolved.x>cfg_.stageX||
      resolved.z < -cfg_.stageZ||resolved.z>cfg_.stageZ||(y.mode==Mode::TwoD&&resolved.z)||
      std::abs(std::int64_t(resolved.x)-y.position.x)>cap||
      std::abs(std::int64_t(resolved.y)-y.position.y)>cap||
      std::abs(std::int64_t(resolved.z)-y.position.z)>cap)return Result::Rejected;
   y.position=resolved;y.grounded=resolved.y==0;
  }
  ++g.elapsed;
  const auto remaining=duration(g.desc)-g.elapsed;
  if(!remaining){
   // A blocked anchor is not a confirmed throw. Never teleport through a stage.
   const auto reason=y.position==target?EventType::GrappleReleased:EventType::GrappleInterrupted;
   if(auto r=end_grapple(g,reason);r!=Result::Ok)return r;
   continue;
  }
  x.state=g.elapsed<g.desc.startup_ticks?State::Grab:State::Throw;
  x.stateTimer=y.stateTimer=static_cast<std::uint16_t>(remaining);
 }
 return Result::Ok;
}
bool World::validate_grapples()const noexcept{
 std::array<bool,MaxFighters>owned{};
 for(std::size_t i=0;i<grapples_.size();++i){
  const auto&g=grapples_[i];if(!g.active)continue;
  const auto*a=slot(g.attacker);const auto*b=slot(g.defender);
  if(!a||!b||g.attacker.slot!=i||g.attacker==g.defender||
     owned[g.attacker.slot]||owned[g.defender.slot]||!valid_grapple_desc(g.desc)||
     (g.facing!=1&&g.facing!=-1)||g.elapsed>=duration(g.desc))return false;
  owned[g.attacker.slot]=owned[g.defender.slot]=true;
  const auto&x=a->f;const auto&y=b->f;
  const auto remaining=duration(g.desc)-g.elapsed;
  if(!x.health||!y.health||x.mode!=y.mode||(!cfg_.friendlyFire&&x.team==y.team)||
     (x.mode==Mode::TwoD&&(g.desc.local_offset.z||g.desc.release_velocity.z))||
     x.state!=(g.elapsed<g.desc.startup_ticks?State::Grab:State::Throw)||y.state!=State::Grappled||
     x.stateTimer!=remaining||y.stateTimer!=remaining||
     x.activeMove!=UINT32_MAX||y.activeMove!=UINT32_MAX||x.velocity!=Vec3{}||y.velocity!=Vec3{})return false;
 }
 return true;
}
Result World::define_move(Id id,Move m)noexcept{auto*s=slot(id);if(!s||!valid(m))return Result::Invalid;if(s->moveCount==MaxMoves)return Result::Capacity;s->moves[s->moveCount++]=m;return Result::Ok;}
Result World::interrupt_attack(Fighter&f)noexcept{
 if(f.activeMove==UINT32_MAX)return Result::Ok;
 if(MaxEvents-eventCount_<2)return Result::Capacity;
 // Closing an already-inactive hitbox is harmless; consumers must not retain it.
 emit(EventType::HitboxOff,f.id,{},0);
 emit(EventType::AttackEnded,f.id,{},0);
 f.activeMove=UINT32_MAX;f.moveFrame=0;return Result::Ok;
}
Result World::transition(Id id,State st,std::uint16_t duration)noexcept{
 auto*s=slot(id);if(!s||st>State::Defeat)return Result::Invalid;auto&f=s->f;
 if(pair(id)||f.health==0||(st==State::Knockout&&f.health>0)||
    (f.stateTimer&&(f.state==State::HitStun||f.state==State::GuardBreak||recovery_locked(f.state))))return Result::Rejected;
 if(duration&&recovery_locked(st)){auto result=interrupt_attack(f);if(result!=Result::Ok)return result;}
 f.state=st;f.stateTimer=duration;return Result::Ok;
}
Result World::set_position(Id id,Vec3 p)noexcept{auto*s=slot(id);if(!s)return Result::Invalid;if(p.y<0||p.x < -cfg_.stageX||p.x>cfg_.stageX||p.z < -cfg_.stageZ||p.z>cfg_.stageZ||(s->f.mode==Mode::TwoD&&p.z))return Result::Invalid;if(pair(id))return Result::Rejected;s->f.position=p;return Result::Ok;}
Result World::set_health(Id id,std::int32_t value)noexcept{auto*s=slot(id);if(!s||value<0||value>s->f.maxHealth)return Result::Invalid;
 if(!value){if(auto*g=pair(id)){auto r=end_grapple(*g,EventType::GrappleInterrupted);if(r!=Result::Ok)return r;}}
 s->f.health=value;if(!value){s->f.state=State::Knockout;s->f.activeMove=UINT32_MAX;}return Result::Ok;}
Result World::submit(Id id,Frame t,Input inp)noexcept{auto*s=slot(id);if(!s||t<frame_||t-frame_>MaxHistory)return Result::Invalid;return s->inputs.push(t,inp);}
Result World::emit(EventType e,Id a,Id b,std::int32_t n)noexcept{if(eventCount_>=MaxEvents)return Result::Capacity;events_[eventCount_++]={frame_,e,a,b,n};return Result::Ok;}
Result World::apply_hit(Slot&a,Slot&b,const Move&m,std::int32_t nominal)noexcept{
 auto&x=a.f;auto&y=b.f;
 const bool held=pair(y.id)!=nullptr;
 if(MaxEvents-eventCount_<(held?3u:2u))return Result::Capacity;
 if(held){auto r=end_grapple(*pair(y.id),EventType::GrappleInterrupted);if(r!=Result::Ok)return r;}
 if(y.state==State::Parry)return emit(EventType::Parried,x.id,y.id,0);
 const bool blocking=(y.state==State::StandingBlock&&m.level!=Level::Low&&m.level!=Level::Grab)||(y.state==State::CrouchingBlock&&m.level!=Level::High&&m.level!=Level::Grab)||(y.state==State::AirBlock&&m.level!=Level::Grab);
 // Reputation of a strike is captured prior to resolution, does not depend on reciprocal knockout.
 std::int64_t damage=std::int64_t(nominal)*cfg_.damagePercent/100;
 damage=damage*std::clamp(x.attack,0,10000)/std::max(1,y.defence);
 damage=std::max<std::int64_t>(0,damage-std::clamp(y.armour,0,Imax));
 if(blocking){y.guard-=sat(damage*cfg_.guardDamagePercent/100,0,y.guard);y.state=y.guard?State::BlockStun:State::GuardBreak;y.stateTimer=y.guard?m.blockStun:40;++stats_.blocks;damage=cfg_.chip?damage/10:0;emit(y.guard?EventType::Blocked:EventType::GuardBroken,x.id,y.id,sat(damage,0,Imax));}
 else{y.state=State::HitStun;y.stateTimer=std::max<std::uint16_t>(4,m.hitStun);++stats_.hits;emit(EventType::Hit,x.id,y.id,sat(damage,0,Imax));}
 y.health-=sat(damage,0,y.health);
 if(!y.health){y.state=State::Knockout;y.activeMove=UINT32_MAX;y.stateTimer=0;++stats_.knockouts;emit(EventType::Knockout,x.id,y.id,0);}
 if(x.combo<cfg_.maxCombo)++x.combo;
 if(m.launcher&&y.juggle<cfg_.maxJuggle){++y.juggle;y.grounded=false;y.velocity.y=200;}
 x.hitstop=m.hitStop;y.hitstop=m.hitStop;return Result::Ok;
}
Result World::damage(Id a,Id b,std::int32_t n,Level level)noexcept{auto*x=slot(a),*y=slot(b);if(!x||!y||a==b||n<0||level>Level::Grab)return Result::Invalid;if((!cfg_.friendlyFire&&x->f.team==y->f.team)||!x->f.health||pair(a)||!y->f.health||y->f.invuln||y->f.state==State::Dodge)return Result::Rejected;Move m;m.damage=n;m.level=level;m.hitStun=20;m.blockStun=8;return apply_hit(*x,*y,m,n);}
bool World::overlap(Box a,Box b)noexcept{auto ok=[](std::int32_t x,std::int32_t y,std::int32_t hx,std::int32_t hy){return hx>=0&&hy>=0&&std::int64_t(x)-y<=std::int64_t(hx)+hy&&std::int64_t(y)-x<=std::int64_t(hx)+hy;};return ok(a.centre.x,b.centre.x,a.half.x,b.half.x)&&ok(a.centre.y,b.centre.y,a.half.y,b.half.y)&&ok(a.centre.z,b.centre.z,a.half.z,b.half.z);}
bool World::swept(Box a,Vec3 delta,Box b)noexcept{auto add=[](std::int32_t a,std::int64_t b){return sat(std::int64_t(a)+b,INT32_MIN,Imax);};a.centre={add(a.centre.x,std::int64_t(delta.x)/2),add(a.centre.y,std::int64_t(delta.y)/2),add(a.centre.z,std::int64_t(delta.z)/2)};a.half={add(a.half.x,std::abs(std::int64_t(delta.x))/2),add(a.half.y,std::abs(std::int64_t(delta.y))/2),add(a.half.z,std::abs(std::int64_t(delta.z))/2)};return overlap(a,b);}
Result convert60(Move&m)noexcept{if(!valid(m))return Result::Invalid;auto n=m;for(auto x:{m.startup,m.active,m.recovery,m.hitStun,m.blockStun,m.hitStop,m.cancelFrom,m.cancelTo,m.hitInterval})if(x>32767)return Result::Overflow;n.startup*=2;n.active*=2;n.recovery*=2;n.hitStun*=2;n.blockStun*=2;n.hitStop*=2;n.cancelFrom*=2;n.cancelTo*=2;n.hitInterval*=2;m=n;return Result::Ok;}
Result World::tick()noexcept {
 World scratch;
 return tick_with_workspace(scratch);
}
Result World::tick_with_workspace(World& scratch)noexcept {
 if(&scratch==this)return Result::Invalid;
 if(frame_==UINT64_MAX||stats_.ticks==UINT64_MAX)return Result::Overflow;
 constexpr std::size_t upper=MaxFighters*MaxFighters*2+MaxFighters*4;
 if(eventCount_>MaxEvents||MaxEvents-eventCount_<upper)return Result::Capacity;
 // Caller-owned staging: callbacks can refuse a position without mutating gameplay state.
 World& next=scratch;next=*this;
 ++next.frame_;++next.stats_.ticks;
 std::array<Strike,MaxFighters*MaxFighters> strikes{};
 std::size_t strikeCount=0;
 std::array<bool,MaxFighters> paused{};
 if(auto r=next.step_grapples(paused);r!=Result::Ok)return r;
 for(std::size_t i=0;i<MaxFighters;++i){auto&s=next.slots_[i];auto&f=s.f;if(!f.alive||paused[i])continue;
  if(f.hitstop){--f.hitstop;paused[i]=true;continue;}
  // Older snapshots may still contain a move in a timed recovery state.
  if(f.stateTimer&&recovery_locked(f.state)){auto result=next.interrupt_attack(f);if(result!=Result::Ok)return result;}
  if(f.invuln)--f.invuln;
  if(f.stateTimer){--f.stateTimer;if(!f.stateTimer&&f.state!=State::Knockout)f.state=State::Idle;}
  const Input inp=input_at(s.inputs,next.frame_);
  const Input previous=input_at(s.inputs,next.frame_-1);
  const bool parry_pressed=(inp.buttons&BtnParry)&&!(previous.buttons&BtnParry);
  if(f.activeMove!=UINT32_MAX){auto&m=s.moves[f.activeMove];auto end=std::uint32_t(m.startup)+m.active+m.recovery;
   if(f.moveFrame>=end){f.activeMove=UINT32_MAX;f.state=State::Idle;next.emit(EventType::AttackEnded,f.id,{},0);}
   else {if(f.moveFrame==m.startup)next.emit(EventType::HitboxOn,f.id,{},0);if(f.moveFrame==std::uint32_t(m.startup)+m.active)next.emit(EventType::HitboxOff,f.id,{},0);++f.moveFrame;}
  }
  if(!f.health)continue;
  if(f.activeMove==UINT32_MAX&&!f.stateTimer){
   if(parry_pressed){f.state=State::Parry;f.stateTimer=5;}
   else if(inp.buttons&BtnDodge){f.state=State::Dodge;f.stateTimer=12;f.invuln=8;}
   else if(inp.buttons&BtnBlock)f.state=State::StandingBlock;
   else if((inp.buttons&BtnJump)&&f.grounded){f.grounded=false;f.state=State::Jumping;f.velocity.y=250;}
   else {bool started=false;for(std::uint32_t j=0;j<s.moveCount;++j){auto&m=s.moves[j];if((inp.buttons&m.button)&&f.stamina>=m.staminaCost&&f.meter>=m.meterCost){f.stamina-=m.staminaCost;f.meter-=m.meterCost;f.activeMove=j;f.moveFrame=0;s.hitCount.fill(0);s.lastHit.fill(0);f.state=m.button==BtnHeavy?State::Heavy:m.button==BtnSpecial?State::Special:m.button==BtnUltimate?State::Ultimate:State::Light;next.emit(EventType::AttackStarted,f.id,{},static_cast<std::int32_t>(j));started=true;break;}}if(!started)f.state=inp.x||inp.z?State::Walking:State::Idle;}
  }
  if(f.stamina<f.maxStamina)++f.stamina;
  if(f.state!=State::HitStun&&f.state!=State::Knockdown){auto speed=f.state==State::Walking?60:0;f.velocity.x=std::int32_t(inp.x)*speed;if(f.mode!=Mode::TwoD)f.velocity.z=std::int32_t(inp.z)*speed;}
  if(f.state==State::Knockdown&&f.grounded){f.velocity.x=static_cast<std::int32_t>(std::int64_t(f.velocity.x)*7/8);f.velocity.z=static_cast<std::int32_t>(std::int64_t(f.velocity.z)*7/8);}
  if(!f.grounded)f.velocity.y=sat(std::int64_t(f.velocity.y)-8,-500,500);
  Vec3 pos{sat(std::int64_t(f.position.x)+f.velocity.x,-cfg_.stageX,cfg_.stageX),sat(std::int64_t(f.position.y)+f.velocity.y,0,Imax),sat(std::int64_t(f.position.z)+f.velocity.z,-cfg_.stageZ,cfg_.stageZ)};
  if(f.mode==Mode::TwoD)pos.z=0;
  if(physics_.resolve){Vec3 altered=pos;if(!physics_.resolve(physics_.context,f.id,pos,&altered))return Result::Rejected;if(altered.y<0||altered.x < -cfg_.stageX||altered.x>cfg_.stageX||altered.z < -cfg_.stageZ||altered.z>cfg_.stageZ||(f.mode==Mode::TwoD&&altered.z))return Result::Rejected;pos=altered;}
  f.position=pos;if(!pos.y){f.grounded=true;f.velocity.y=0;}
 }
 // Gather all valid attacks BEFORE applying any damage or hitstop. Slot order affects event order only.
 for(std::size_t i=0;i<MaxFighters;++i){auto&a=next.slots_[i];auto&af=a.f;if(!af.alive||!af.health||paused[i]||af.activeMove==UINT32_MAX)continue;
  auto&m=a.moves[af.activeMove];if(af.moveFrame<m.startup||af.moveFrame>std::uint32_t(m.startup)+m.active)continue;
  for(std::size_t j=0;j<MaxFighters;++j){auto&b=next.slots_[j];const auto&bf=b.f;
   if(!bf.alive||!bf.health||i==j||(!cfg_.friendlyFire&&af.team==bf.team)||bf.invuln||bf.state==State::Dodge||a.hitCount[j]>=m.maxHits||(a.hitCount[j]&&next.frame_-a.lastHit[j]<m.hitInterval)||(m.launcher&&bf.juggle>=cfg_.maxJuggle))continue;
   if(std::abs(std::int64_t(af.position.x)-bf.position.x)>m.range||std::abs(std::int64_t(af.position.z)-bf.position.z)>1000)continue;
   auto damage=m.damage;if(af.combo)damage=sat(std::int64_t(damage)*std::max(20,100-int(af.combo)*10)/100,0,Imax);
   strikes[strikeCount++]={static_cast<std::uint8_t>(i),static_cast<std::uint8_t>(j),af.activeMove,damage};
  }
 }
 for(std::size_t i=0;i<strikeCount;++i){auto h=strikes[i];auto&a=next.slots_[h.attacker];auto&b=next.slots_[h.target];auto&m=a.moves[h.moveIndex];
  // Knockouts do not nullify an already committed attack. Never repeat a knockout event.
  if(!b.f.health)continue;
  auto result=next.apply_hit(a,b,m,h.damage);if(result!=Result::Ok)return result;
  ++a.hitCount[h.target];a.lastHit[h.target]=next.frame_;
 }
 for(auto&s:next.slots_)if(s.f.alive&&s.f.state!=State::HitStun&&s.f.combo&&s.f.activeMove==UINT32_MAX)s.f.combo=0;
 *this=std::move(next);return Result::Ok;
}
Result World::save(std::vector<std::uint8_t>&out)const {
 try{
 std::vector<std::uint8_t>buf;buf.reserve(135000);Writer w{buf};
 w.u(0x3254424d,4);w.u(3,2);w.u(frame_);for(auto n:{stats_.ticks,stats_.hits,stats_.blocks,stats_.knockouts})w.u(n);
 w.u(cfg_.friendlyFire,1);w.u(cfg_.chip,1);w.u(static_cast<std::uint32_t>(cfg_.damagePercent),4);w.u(static_cast<std::uint32_t>(cfg_.guardDamagePercent),4);w.u(cfg_.maxCombo,2);w.u(cfg_.maxJuggle,2);w.u(static_cast<std::uint32_t>(cfg_.stageX),4);w.u(static_cast<std::uint32_t>(cfg_.stageZ),4);
 for(const auto&s:slots_){auto&f=s.f;w.u(f.id.generation,4);w.u(f.alive,1);if(!f.alive)continue;
 w.u(f.team,1);w.u(static_cast<unsigned>(f.state),1);w.u(static_cast<unsigned>(f.mode),1);vec(w,f.position);vec(w,f.velocity);w.u(static_cast<std::uint8_t>(f.facing),1);
 for(auto n:{f.health,f.maxHealth,f.stamina,f.maxStamina,f.meter,f.guard,f.maxGuard,f.attack,f.defence,f.armour})w.u(static_cast<std::uint32_t>(n),4);
 for(auto n:{f.stateTimer,f.invuln,f.hitstop,f.combo,f.juggle})w.u(n,2);
 w.u(f.activeMove,4);w.u(f.moveFrame,4);w.u(f.comboDamage,4);w.u(f.grounded,1);w.u(s.moveCount,4);
 for(std::uint32_t j=0;j<s.moveCount;++j)move(w,s.moves[j]);
 w.u(s.inputs.count,4);w.u(s.inputs.head,4);
 for(auto sample:s.inputs.ring){w.u(sample.tick);w.u(static_cast<std::uint8_t>(sample.value.x),1);w.u(static_cast<std::uint8_t>(sample.value.z),1);w.u(sample.value.buttons,2);}
 for(auto n:s.lastHit)w.u(n);
 for(auto n:s.hitCount)w.u(n,1);
 }
 // Snapshot schema 3 appends sorted, active pairs after the existing slots.
 std::uint8_t pairs=0;for(const auto&g:grapples_)if(g.active)++pairs;
 w.u(pairs,1);
 for(const auto&g:grapples_)if(g.active){
  w.u(g.attacker.slot,4);w.u(g.attacker.generation,4);w.u(g.defender.slot,4);w.u(g.defender.generation,4);
  vec(w,g.desc.local_offset);vec(w,g.desc.release_velocity);
  w.u(static_cast<std::uint32_t>(g.desc.capture_range),4);
  w.u(static_cast<std::uint32_t>(g.desc.correction_per_substep),4);
  w.u(static_cast<std::uint32_t>(g.desc.damage),4);
  for(auto t:{g.desc.startup_ticks,g.desc.controlled_ticks,g.desc.tech_ticks,g.desc.recovery_ticks,g.elapsed})w.u(t,2);
  w.u(static_cast<std::uint8_t>(g.facing),1);
 }
 w.u(static_cast<std::uint32_t>(eventCount_),4);for(std::size_t i=0;i<eventCount_;++i){auto e=events_[i];w.u(e.tick);w.u(static_cast<unsigned>(e.type),1);w.u(e.source.slot,4);w.u(e.source.generation,4);w.u(e.target.slot,4);w.u(e.target.generation,4);w.u(static_cast<std::uint32_t>(e.value),4);}
 w.u(hash(buf));out.swap(buf);return Result::Ok;
 }catch(...){return Result::Capacity;}
}
Result World::load(std::span<const std::uint8_t>buf)noexcept{
 if(buf.size()<16||buf.size()>2000000)return Result::Corrupt;
 try{
 auto next=std::make_unique<World>();Reader r{buf};if(r.u(4)!=0x3254424d)return Result::Corrupt;
 const auto version=r.u(2);if(version!=2&&version!=3)return Result::Corrupt;
 next->frame_=r.u();next->stats_.ticks=r.u();next->stats_.hits=r.u();next->stats_.blocks=r.u();next->stats_.knockouts=r.u();
 auto ff=r.u(1),chip=r.u(1);if(ff>1||chip>1)return Result::Corrupt;next->cfg_.friendlyFire=ff!=0;next->cfg_.chip=chip!=0;
 next->cfg_.damagePercent=static_cast<std::int32_t>(static_cast<std::uint32_t>(r.u(4)));next->cfg_.guardDamagePercent=static_cast<std::int32_t>(static_cast<std::uint32_t>(r.u(4)));next->cfg_.maxCombo=static_cast<std::uint16_t>(r.u(2));next->cfg_.maxJuggle=static_cast<std::uint16_t>(r.u(2));next->cfg_.stageX=static_cast<std::int32_t>(static_cast<std::uint32_t>(r.u(4)));next->cfg_.stageZ=static_cast<std::int32_t>(static_cast<std::uint32_t>(r.u(4)));
 if(!r.ok||next->stats_.ticks!=next->frame_||next->cfg_.damagePercent<0||next->cfg_.damagePercent>1000||next->cfg_.guardDamagePercent<0||next->cfg_.guardDamagePercent>1000||!next->cfg_.maxCombo||!next->cfg_.maxJuggle||next->cfg_.stageX<1000||next->cfg_.stageZ<1000)return Result::Corrupt;
 for(std::size_t i=0;i<MaxFighters;++i){auto&s=next->slots_[i];auto&f=s.f;f.id.generation=static_cast<std::uint32_t>(r.u(4));auto alive=r.u(1);if(!r.ok||!f.id.generation||alive>1)return Result::Corrupt;f.alive=alive!=0;if(!f.alive)continue;
 f.team=static_cast<std::uint8_t>(r.u(1));f.state=static_cast<State>(r.u(1));f.mode=static_cast<Mode>(r.u(1));f.position=vec(r);f.velocity=vec(r);f.facing=static_cast<std::int8_t>(r.u(1));
 std::int32_t*values[]={&f.health,&f.maxHealth,&f.stamina,&f.maxStamina,&f.meter,&f.guard,&f.maxGuard,&f.attack,&f.defence,&f.armour};for(auto*p:values)*p=static_cast<std::int32_t>(static_cast<std::uint32_t>(r.u(4)));
 std::uint16_t*durations[]={&f.stateTimer,&f.invuln,&f.hitstop,&f.combo,&f.juggle};for(auto*p:durations)*p=static_cast<std::uint16_t>(r.u(2));
 f.activeMove=static_cast<std::uint32_t>(r.u(4));f.moveFrame=static_cast<std::uint32_t>(r.u(4));f.comboDamage=static_cast<std::uint32_t>(r.u(4));auto grounded=r.u(1);f.grounded=grounded!=0;s.moveCount=static_cast<std::uint32_t>(r.u(4));
 if(!r.ok||f.state>State::Defeat||f.mode>Mode::ThreeD||(f.facing!=1&&f.facing!=-1)||grounded>1||f.health<0||f.maxHealth<=0||f.health>f.maxHealth||f.stamina<0||f.maxStamina<0||f.stamina>f.maxStamina||f.meter<0||f.guard<0||f.maxGuard<0||f.guard>f.maxGuard||f.attack<0||f.defence<0||f.armour<0||f.combo>next->cfg_.maxCombo||f.juggle>next->cfg_.maxJuggle||s.moveCount>MaxMoves||(f.activeMove!=UINT32_MAX&&f.activeMove>=s.moveCount)||(!f.health&&f.state!=State::Knockout)||f.position.y<0||f.position.x < -next->cfg_.stageX||f.position.x>next->cfg_.stageX||f.position.z < -next->cfg_.stageZ||f.position.z>next->cfg_.stageZ||(f.mode==Mode::TwoD&&f.position.z))return Result::Corrupt;
 for(std::uint32_t j=0;j<s.moveCount;++j){s.moves[j]=move(r);if(!r.ok||!valid(s.moves[j]))return Result::Corrupt;}
 if(f.activeMove!=UINT32_MAX&&f.moveFrame>std::uint32_t(s.moves[f.activeMove].startup)+s.moves[f.activeMove].active+s.moves[f.activeMove].recovery)return Result::Corrupt;
 s.inputs.count=static_cast<std::uint32_t>(r.u(4));s.inputs.head=static_cast<std::uint32_t>(r.u(4));if(!r.ok||s.inputs.count>MaxHistory||s.inputs.head>=MaxHistory||(s.inputs.count<MaxHistory&&s.inputs.head!=s.inputs.count))return Result::Corrupt;
 for(auto&v:s.inputs.ring){v.tick=r.u();v.value.x=static_cast<std::int8_t>(r.u(1));v.value.z=static_cast<std::int8_t>(r.u(1));v.value.buttons=static_cast<std::uint16_t>(r.u(2));if(!r.ok||v.value.x<-1||v.value.x>1||v.value.z<-1||v.value.z>1)return Result::Corrupt;}
 Frame prev=0;for(std::size_t j=s.inputs.count;j>0;--j){auto sample=s.inputs.recent(j-1);if((j!=s.inputs.count&&sample.tick<=prev)||(sample.tick>next->frame_&&sample.tick-next->frame_>MaxHistory))return Result::Corrupt;prev=sample.tick;}
 for(auto&v:s.lastHit){v=r.u();if(v>next->frame_)return Result::Corrupt;}
 for(auto&v:s.hitCount)v=static_cast<std::uint8_t>(r.u(1));
 }
 if(version==3){
  const auto count=r.u(1);if(!r.ok||count>MaxFighters/2)return Result::Corrupt;
  std::uint32_t previous=0;
  for(std::uint64_t i=0;i<count;++i){
   GrappleState g{};
   g.attacker={static_cast<std::uint32_t>(r.u(4)),static_cast<std::uint32_t>(r.u(4))};
   g.defender={static_cast<std::uint32_t>(r.u(4)),static_cast<std::uint32_t>(r.u(4))};
   g.desc.local_offset=vec(r);g.desc.release_velocity=vec(r);
   g.desc.capture_range=static_cast<std::int32_t>(static_cast<std::uint32_t>(r.u(4)));
   g.desc.correction_per_substep=static_cast<std::int32_t>(static_cast<std::uint32_t>(r.u(4)));
   g.desc.damage=static_cast<std::int32_t>(static_cast<std::uint32_t>(r.u(4)));
   g.desc.startup_ticks=static_cast<std::uint16_t>(r.u(2));
   g.desc.controlled_ticks=static_cast<std::uint16_t>(r.u(2));
   g.desc.tech_ticks=static_cast<std::uint16_t>(r.u(2));
   g.desc.recovery_ticks=static_cast<std::uint16_t>(r.u(2));
   g.elapsed=static_cast<std::uint16_t>(r.u(2));g.facing=static_cast<std::int8_t>(r.u(1));g.active=true;
   if(!r.ok||g.attacker.slot>=MaxFighters||(i&&g.attacker.slot<=previous))return Result::Corrupt;
   previous=g.attacker.slot;next->grapples_[g.attacker.slot]=g;
  }
  if(!next->validate_grapples())return Result::Corrupt;
 }
 next->eventCount_=static_cast<std::size_t>(r.u(4));if(!r.ok||next->eventCount_>MaxEvents)return Result::Corrupt;
 for(std::size_t i=0;i<next->eventCount_;++i){auto&e=next->events_[i];e.tick=r.u();e.type=static_cast<EventType>(r.u(1));e.source.slot=static_cast<std::uint32_t>(r.u(4));e.source.generation=static_cast<std::uint32_t>(r.u(4));e.target.slot=static_cast<std::uint32_t>(r.u(4));e.target.generation=static_cast<std::uint32_t>(r.u(4));e.value=static_cast<std::int32_t>(static_cast<std::uint32_t>(r.u(4)));if(!r.ok||e.type>(version==2?EventType::WallBounce:EventType::GrappleInterrupted)||e.tick>next->frame_||e.source.slot>=MaxFighters)return Result::Corrupt;}
 if(!r.ok||r.pos+8!=buf.size()||hash(buf.first(r.pos))!=r.u())return Result::Corrupt;
 next->physics_=physics_;*this=std::move(*next);return Result::Ok;
 }catch(...){return Result::Capacity;}
}
std::uint64_t World::checksum()const{std::vector<std::uint8_t>b;return save(b)==Result::Ok?hash(b):0;}
} // namespace mtb::fighting::advanced
