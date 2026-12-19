// Fighting preview soak: drives the same per-step sequence main.cpp runs for
// the fighting preview (move_fighters, FightingStageRuntime::step,
// build_fighter_hitboxes, MatchRuntime::tick for both teams) with seeded
// random pads, including NaN, infinite and disconnected sticks, for every team
// size and with the lava finisher. Checks that the loop never stalls on a bad
// reading and that positions, health and the round stay consistent.
#include "../Source/Core/fighting_movement.hpp"
#include "../Source/Core/fighting_stage_runtime.hpp"
#include "../Source/Core/fighting_dynamic_hitboxes.hpp"
#include "../Source/Core/fighting_preview_moves.hpp"
#include <cmath>
#include <cstdlib>
#include <cstdint>
#include <limits>
using namespace mtb::fighting;
using Pads=std::array<mtb::input::GamepadState,2>;
using Pos=std::array<mtb::scene2d::Bounds,2>;

struct Rng{std::uint64_t s;std::uint32_t next(){s^=s<<13;s^=s>>7;s^=s<<17;return std::uint32_t(s>>11);}
 double unit(){return next()/double(0xffffffffu>>0);}};

static mtb::input::GamepadState random_pad(Rng& r){
 mtb::input::GamepadState p{};
 const auto pick=r.next()%20;
 p.connected=pick!=0;
 if(pick==1)p.lx=std::numeric_limits<double>::quiet_NaN();
 else if(pick==2)p.lx=(r.next()&1?1:-1)*std::numeric_limits<double>::infinity();
 else if(pick==3)p.lx=(r.unit()-.5)*40; // out-of-range stick
 else p.lx=r.unit()*2-1;
 p.buttons=r.next()%3==0?0x1000u:0u;
 if(r.next()%4==0)p.buttons|=r.next()%16; // d-pad directions, for the special
 return p;
}

// Mirrors the preview set-up in main.cpp (control 142 toggled on).
static void start(FightingStageRuntime& rt,TeamSize size,bool automatic,bool lava,Pos& pos){
 rt={};rt.reset(size,1000,automatic);pos={{{100,0,40,100},{500,0,40,100}}};
 if(lava)rt.add_finisher(mtb::stage::FinisherKind::Lava,320,50,1.2,3);
 for(unsigned team=1;team<=2;++team)if(!add_preview_moves(rt.match(),team))std::abort();
}

static unsigned team_hp(const MatchRuntime& m,unsigned team){
 const auto* h=m.roster().active_health(team);return h?h->hp:0;
}

int main(){
 const TeamSize sizes[]={TeamSize::Solo,TeamSize::Trio,TeamSize::Six};
 unsigned rounds_finished=0,hits=0;
 for(unsigned seed=1;seed<=24;++seed){
  Rng r{0x9e3779b97f4a7c15ull*seed};
  FightingStageRuntime rt;Pos pos;
  const auto size=sizes[seed%3];
  PreviewFacing facing;
  start(rt,size,seed%2==0,seed%4<2,pos);
  if(rt.match().roster().round().state()!=RoundState::Fighting)return 1;
  std::uint64_t frame=0;
  unsigned prev_hp[2]={team_hp(rt.match(),1),team_hp(rt.match(),2)};
  unsigned prev_active[2]={rt.match().roster().round().active(1),rt.match().roster().round().active(2)};
  Pads pads{};
  for(unsigned step=0;step<20000&&rt.match().roster().round().state()==RoundState::Fighting;++step){
   if(step%7==0)pads={random_pad(r),random_pad(r)};
   // 1. Walking never fails on pad readings, keeps both fighters in the
   //    arena and never lets them overlap (both stand on y=0).
   if(!move_fighters(pos,pads,640,180,0.01))return 2;
   for(const auto& b:pos)if(!std::isfinite(b.x)||b.x<0||b.x+b.width>640)return 3;
   if(pos[0].intersects(pos[1]))return 4;
   // 2. Finishers and effects advance every step.
   if(!rt.step(0.01,pos[0],pos[1]))return 5;
   // 3. Hitboxes build from any reachable position.
   HitboxWorld world;
   if(!build_fighter_hitboxes(pos,60,world))return 6;
   ++frame;
   // As main.cpp: the pads are read relative to the way each fighter faces.
   facing.update(pos);
   const Pads rel{{facing_relative(pads[0],facing.faces_left(1)),facing_relative(pads[1],facing.faces_left(2))}};
   // 4. A tick for each team succeeds while the round is on (a bad stick
   //    reading must not stall the match); once a team falls the round may
   //    end between the two ticks.
   //    With manual replacement (control 145 off) a team whose fighter fell
   //    has no active fighter: its tick is refused until the player picks the
   //    next one, as the preview's replacement buttons do.
   for(unsigned t=1;t<=2;++t){
    if(rt.match().roster().round().state()!=RoundState::Fighting)break;
    const bool waiting=!rt.match().roster().active_health(t);
    const bool ok=t==1?rt.match().tick(1,frame,rel[0],world,1,4,100):rt.match().tick(2,frame,rel[1],world,3,2,100);
    if(waiting){
     if(ok||rt.match().roster().round().auto_advance())return 7;
     unsigned slot=0;while(slot<6&&!rt.match().select_next(t,slot))++slot;
     if(slot==6||!rt.match().roster().active_health(t))return 16;
    }else if(!ok)return 8;
   }
   // 5. Health only drops for the same fighter; a fresh fighter starts full.
   for(unsigned t=1;t<=2;++t){
    const auto active=rt.match().roster().round().active(t);
    const auto hp=team_hp(rt.match(),t);
    if(rt.match().roster().round().state()!=RoundState::Fighting)break;
    if(active==prev_active[t-1]){if(hp>prev_hp[t-1])return 9;if(hp<prev_hp[t-1])++hits;}
    else if(hp!=1000&&rt.match().roster().active_health(t))return 10;
    prev_hp[t-1]=hp;prev_active[t-1]=active;
   }
  }
  const auto state=rt.match().roster().round().state();
  if(state==RoundState::TeamOneWins||state==RoundState::TeamTwoWins){
   ++rounds_finished;
   // 6. After the round ends, ticks are refused and nothing changes.
   HitboxWorld world;build_fighter_hitboxes(pos,60,world);
   if(rt.match().tick(1,frame+1,pads[0],world,1,4,100)||rt.match().tick(2,frame+1,pads[1],world,3,2,100))return 11;
   // 7. Restarting the preview gives a fresh, full-health round.
   start(rt,size,true,false,pos);
   if(rt.match().roster().round().state()!=RoundState::Fighting||team_hp(rt.match(),1)!=1000||team_hp(rt.match(),2)!=1000)return 12;
  }else if(state!=RoundState::Fighting)return 13;
 }
 // The random pads attack often enough that hits land and some rounds end.
 if(!hits)return 14;
 if(!rounds_finished)return 15;
 return 0;
}
