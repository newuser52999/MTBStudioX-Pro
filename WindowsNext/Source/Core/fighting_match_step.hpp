#pragma once
// Build the Core simulation without FP contraction (-ffp-contract=off; MSVC
// /fp:precise, the default): fused multiply-adds change the state hashes.
// One fixed-step 2D match, shared by every host (AppShell preview, editor fight
// view, headless replay tests). This is the loop AppShell ran inline, moved here
// unchanged, plus guard input. Interface version: fighting_match_step 1.
//
// Tick input: two GamepadState values per step, already resolved by the host
// (keyboard, controller or CPU). lx walks (screen space, +1 right). Buttons are
// screen-relative preview_buttons (up, down, back = left, forward = right,
// attack) plus guard below. Positions are arena units, 640 wide.
#include "fighting_dynamic_hitboxes.hpp"
#include "fighting_knockback.hpp"
#include "fighting_movement.hpp"
#include "fighting_preview_moves.hpp"
#include "fighting_stage_runtime.hpp"
#include <array>
#include <bit>
#include <cstdint>
#include <cstring>

namespace mtb::fighting {
inline constexpr unsigned match_step_version=1;
namespace preview_buttons { constexpr std::uint64_t guard=0x4000; }

struct MatchConfig {
 double arena=640,walk=180,dt=0.01,reach=60;
 unsigned damage=100,hp=1000;
 TeamSize team=TeamSize::Solo;
};

struct MatchState {
 FightingStageRuntime stage;
 std::array<scene2d::Bounds,2> positions{{{100,0,40,100},{500,0,40,100}}};
 FightingKnockback knockback;
 PreviewFacing facing;
 std::uint64_t frame=0,steps=0;
};

// Same start as AppShell's fighting preview (automatic replacements on).
inline bool valid_config(const MatchConfig& c){
 auto pos=[](double v){return std::isfinite(v)&&v>0;};
 return pos(c.arena)&&pos(c.walk)&&pos(c.dt)&&c.dt<=0.25&&pos(c.reach)&&c.hp>0&&
        (c.team==TeamSize::Solo||c.team==TeamSize::Trio||c.team==TeamSize::Six);
}
inline bool reset_match(MatchState& m,const MatchConfig& c){
 if(!valid_config(c))return false;
 m.stage={};m.positions={{{100,0,40,100},{500,0,40,100}}};m.frame=m.steps=0;
 if(!m.stage.reset(c.team,c.hp,true))return false;
 if(!m.knockback.reset(m.positions,c.arena))return false;
 m.facing.reset();m.facing.update(m.positions);
 for(unsigned team=1;team<=2;++team)if(!add_preview_moves(m.stage.match(),team))return false;
 return true;
}

inline bool fighting(MatchState& m){return m.stage.match().roster().round().state()==RoundState::Fighting;}

// One fixed step on a host's own objects (AppShell keeps them as globals).
// Returns false when the round is over or a runtime refused.
inline bool step_match_parts(FightingStageRuntime& stage,std::array<scene2d::Bounds,2>& positions,FightingKnockback& knockback,
                             PreviewFacing& facing,std::uint64_t& frame,std::array<input::GamepadState,2> pads,const MatchConfig& c){
 auto& match=stage.match();
 if(match.roster().round().state()!=RoundState::Fighting)return false;
 // Guard: held while not attacking. Holding guard also stops walking.
 for(unsigned i=0;i<2;++i){
  const bool guard=(pads[i].buttons&preview_buttons::guard)!=0&&!match.attacking(i+1);
  match.set_blocking(i+1,guard);
  if(guard){pads[i].lx=0;pads[i].buttons&=~std::uint32_t(preview_buttons::attack);}
 }
 if(!move_fighters(positions,pads,c.arena,c.walk,c.dt))return false;
 // Knockback slides on top of walking; a refused step starts it over from here.
 if(!knockback.ready()||!knockback.step(positions,c.dt))knockback.reset(positions,c.arena);
 stage.step(c.dt,positions[0],positions[1]);
 HitboxWorld world;
 if(!build_fighter_hitboxes(positions,c.reach,world))return true;
 auto centre=[&](unsigned i){return positions[i].x+positions[i].width*.5;};
 ++frame;
 facing.update(positions);
 const std::array<input::GamepadState,2> relative{{facing_relative(pads[0],facing.faces_left(1)),facing_relative(pads[1],facing.faces_left(2))}};
 // The match says which attack landed; a finishing blow slides too, although
 // the next fighter of the team comes in at full health.
 match.tick(1,frame,relative[0],world,1,4,c.damage);
 if(match.last_hit(1).landed)knockback.hit(2,centre(0));
 match.tick(2,frame,relative[1],world,3,2,c.damage);
 if(match.last_hit(2).landed)knockback.hit(1,centre(1));
 return true;
}

inline bool step_match(MatchState& m,const std::array<input::GamepadState,2>& pads,const MatchConfig& c){
 if(!fighting(m))return false;
 ++m.steps;
 return step_match_parts(m.stage,m.positions,m.knockback,m.facing,m.frame,pads,c);
}

// State hash for replay comparison (FNV-1a over the observable state).
inline std::uint64_t match_hash(MatchState& m){
 std::uint64_t h=1469598103934665603ull;
 auto mix=[&](const void* p,std::size_t n){auto* b=static_cast<const unsigned char*>(p);for(std::size_t i=0;i<n;++i){h^=b[i];h*=1099511628211ull;}};
 auto num=[&](double d){const auto u=std::bit_cast<std::uint64_t>(d==0?0.0:d);mix(&u,8);};
 mix(&m.frame,8);mix(&m.steps,8);
 for(const auto& p:m.positions){num(p.x);num(p.y);}
 const auto& roster=m.stage.match().roster();
 const auto state=unsigned(roster.round().state());mix(&state,4);
 for(unsigned t=1;t<=2;++t){
  const unsigned slot=roster.round().active(t);mix(&slot,4);
  const auto* hp=roster.active_health(t);const unsigned v=hp?hp->hp:0u,g=hp&&hp->blocking;mix(&v,4);mix(&g,4);
  const unsigned a=m.stage.match().attacking(t);mix(&a,4);
  num(m.knockback.slide_speed(t));
 }
 return h;
}

// Adjustable CPU opponent: deterministic from (seed, frame, state). Level 0 idles,
// 1..3 approach, attack in reach and guard more often as the level rises.
struct CpuOpponent {
 std::uint64_t seed=1;unsigned level=2;
 input::GamepadState pad(const MatchState& m,unsigned team)const{
  input::GamepadState out;out.connected=true;
  if(level==0||team<1||team>2)return out;
  const unsigned me=team-1,other=1-me;
  const double gap=(m.positions[other].x+m.positions[other].width*.5)-(m.positions[me].x+m.positions[me].width*.5);
  // Decisions hold for 12 steps (120 ms) so a guard or approach lasts.
  std::uint64_t r=seed^((m.steps/12+1)*0x9E3779B97F4A7C15ull);r^=r>>31;r*=0xBF58476D1CE4E5B9ull;r^=r>>29;
  const unsigned roll=unsigned(r%100);
  const bool inReach=std::abs(gap)<80;
  if(!inReach){out.lx=gap<0?-1:1;return out;}
  if(roll<5*level)out.buttons|=std::uint32_t(preview_buttons::guard);
  else if(roll<5*level+6*level)out.buttons|=std::uint32_t(preview_buttons::attack);
  return out;
 }
};
}
