#pragma once
// Bout: rounds on top of fighting_match_step. Interface version: fighting_bout 2.
// Round timer, best-of-N, draws on time (equal health), round intro and
// outro, and hit reactions: hitstun on a landed hit, knockdown on a heavy or
// finishing hit, then a rising (recovery) phase. A fighter in a reaction
// gets neutral input. Advanced rules (cancels, parries, counters, supers...)
// are not here: they arrive as ChatGPT modules behind this interface.
#include "fighting_match_step.hpp"
#include <algorithm>
#include <cmath>

namespace mtb::fighting {
// 2: guarded hits give block stun and the hash covers the rules. Bout 1
// replays don't replay the same fight and are refused.
inline constexpr unsigned bout_version=2;

struct BoutRules {
 unsigned round_seconds=60;      // 0 = no timer
 unsigned rounds_to_win=2;       // best of three
 unsigned max_rounds=5;          // draws can't go on for ever
 unsigned intro_steps=100;       // "Round N - Fight!"
 unsigned outro_steps=150;       // K.O. / Time / Draw shown
 unsigned hitstun_steps=18;
 unsigned knockdown_damage=150;  // at or above: knocked down (preview special is 180)
 unsigned down_steps=60,rise_steps=30;
};
inline bool valid_rules(const BoutRules& r){
 return r.rounds_to_win>=1&&r.rounds_to_win<=9&&r.max_rounds>=2*r.rounds_to_win-1&&r.max_rounds<=99&&
        r.round_seconds<=999&&r.intro_steps<=1000&&r.outro_steps<=1000&&r.hitstun_steps<=600&&r.down_steps<=600&&r.rise_steps<=600;
}

enum class Reaction : unsigned { None, Hitstun, Down, Rising, Blockstun }; // Blockstun: hitstun_steps / 3 after a guarded hit
enum class BoutPhase : unsigned { Intro, Fighting, RoundOver, Finished };
enum class RoundEnd : unsigned { None, KnockOut, TimeOut, Draw };

struct FighterReaction { Reaction kind=Reaction::None; unsigned left=0; };

struct BoutState {
 MatchState match;
 BoutRules rules;
 BoutPhase phase=BoutPhase::Intro;
 unsigned round=1,phase_left=0;
 std::array<unsigned,2> wins{};
 unsigned round_winner=0;  // 0 none or draw
 RoundEnd round_end=RoundEnd::None;
 unsigned bout_winner=0;   // 0 while running or a drawn bout
 std::uint64_t round_steps=0,steps=0;
 std::array<FighterReaction,2> reaction{};
 std::uint64_t steps_per_second=100; // 1 / MatchConfig::dt, set by start_bout
 std::uint64_t round_limit()const{return std::uint64_t(rules.round_seconds)*steps_per_second;}
 unsigned seconds_left()const{
  if(!rules.round_seconds)return 0;
  const auto total=round_limit();
  return round_steps>=total?0u:unsigned((total-round_steps+steps_per_second-1)/steps_per_second);
 }
};

inline bool start_bout(BoutState& b,const MatchConfig& c,const BoutRules& rules){
 if(!valid_rules(rules)||!reset_match(b.match,c))return false;
 b.rules=rules;b.round=1;b.phase_left=rules.intro_steps;
 b.phase=rules.intro_steps?BoutPhase::Intro:BoutPhase::Fighting; // same as later rounds
 b.steps_per_second=std::max<std::uint64_t>(1,std::uint64_t(std::llround(1.0/c.dt)));
 b.wins={};b.round_winner=0;b.round_end=RoundEnd::None;b.bout_winner=0;b.round_steps=0;b.steps=0;b.reaction={};
 return true;
}

namespace bout_detail {
inline void react(BoutState& b,unsigned victim,const HitReport& hit){
 auto& r=b.reaction[victim];
 b.match.stage.match().interrupt(victim+1); // a stunned fighter can't finish its move
 const auto* h=b.match.stage.match().roster().active_health(victim+1);
 if(h&&h->blocking&&!hit.knocked_out){ // guarded: short block stun, never a knockdown
  if(r.kind==Reaction::None||r.kind==Reaction::Blockstun)r={Reaction::Blockstun,std::max(1u,b.rules.hitstun_steps/3)};
  return;
 }
 if(hit.knocked_out||hit.damage>=b.rules.knockdown_damage)r={Reaction::Down,b.rules.down_steps};
 else if(r.kind!=Reaction::Down&&r.kind!=Reaction::Rising)r={Reaction::Hitstun,b.rules.hitstun_steps};
}
inline void tick_reactions(BoutState& b){
 for(auto& r:b.reaction){
  if(r.kind==Reaction::None)continue;
  if(r.left>0)--r.left;
  if(r.left==0){
   if(r.kind==Reaction::Down&&b.rules.rise_steps)r={Reaction::Rising,b.rules.rise_steps};
   else r={};
  }
 }
}
inline void end_round(BoutState& b,unsigned winner,RoundEnd how){
 b.round_winner=winner;b.round_end=how;
 if(winner)++b.wins[winner-1];
 b.phase=BoutPhase::RoundOver;b.phase_left=b.rules.outro_steps;
}
}

// One fixed step of the bout. Returns false only when the bout has finished
// or a runtime refused.
inline bool step_bout(BoutState& b,std::array<input::GamepadState,2> pads,const MatchConfig& c){
 using namespace bout_detail;
 if(b.phase==BoutPhase::Finished)return false;
 ++b.steps;
 if(b.phase==BoutPhase::Intro){
  if(b.phase_left)--b.phase_left;
  if(!b.phase_left)b.phase=BoutPhase::Fighting;
  return true;
 }
 if(b.phase==BoutPhase::RoundOver){
  tick_reactions(b);
  if(b.phase_left)--b.phase_left;
  if(b.phase_left)return true;
  const unsigned need=b.rules.rounds_to_win;
  if(b.wins[0]>=need||b.wins[1]>=need||b.round>=b.rules.max_rounds){
   b.bout_winner=b.wins[0]>=need?1:b.wins[1]>=need?2:b.wins[0]>b.wins[1]?1:b.wins[1]>b.wins[0]?2:0;
   b.phase=BoutPhase::Finished;return true;
  }
  ++b.round;
  if(!reset_match(b.match,c))return false;
  b.round_steps=0;b.reaction={};b.round_winner=0;b.round_end=RoundEnd::None;
  b.phase=BoutPhase::Intro;b.phase_left=b.rules.intro_steps;
  if(!b.phase_left)b.phase=BoutPhase::Fighting;
  return true;
 }
 // Fighting. Fighters in a reaction can't act.
 for(unsigned i=0;i<2;++i)if(b.reaction[i].kind!=Reaction::None){
  const bool connected=pads[i].connected;
  const auto keep=b.reaction[i].kind==Reaction::Blockstun?pads[i].buttons&std::uint32_t(preview_buttons::guard):0u; // still guarding
  pads[i]={};pads[i].connected=connected;pads[i].buttons=keep;
 }
 if(!step_match(b.match,pads,c)&&fighting(b.match))return false;
 ++b.round_steps;
 tick_reactions(b);
 for(unsigned t=1;t<=2;++t){const auto hit=b.match.stage.match().last_hit(t);if(hit.landed)react(b,2-t,hit);}
 const auto state=b.match.stage.match().roster().round().state();
 if(state==RoundState::TeamOneWins){end_round(b,1,RoundEnd::KnockOut);return true;}
 if(state==RoundState::TeamTwoWins){end_round(b,2,RoundEnd::KnockOut);return true;}
 if(b.rules.round_seconds&&b.round_steps>=b.round_limit()){
  const auto& roster=b.match.stage.match().roster();
  const unsigned h1=roster.active_health(1)?roster.active_health(1)->hp:0,h2=roster.active_health(2)?roster.active_health(2)->hp:0;
  if(h1==h2)end_round(b,0,RoundEnd::Draw);else end_round(b,h1>h2?1:2,RoundEnd::TimeOut);
 }
 return true;
}

inline std::uint64_t bout_hash(BoutState& b){
 std::uint64_t h=match_hash(b.match);
 auto mix=[&](std::uint64_t v){h^=v+0x9E3779B97F4A7C15ull+(h<<6)+(h>>2);};
 mix(unsigned(b.phase));mix(b.round);mix(b.phase_left);mix(b.wins[0]);mix(b.wins[1]);mix(b.round_winner);
 mix(unsigned(b.round_end));mix(b.bout_winner);mix(b.round_steps);mix(b.steps);
 for(const auto& r:b.reaction){mix(unsigned(r.kind));mix(r.left);}
 const auto& u=b.rules; // rules travel in the replay header; hash them too
 for(unsigned v:{u.round_seconds,u.rounds_to_win,u.max_rounds,u.intro_steps,u.outro_steps,u.hitstun_steps,u.knockdown_damage,u.down_steps,u.rise_steps})mix(v);
 return h;
}
}
