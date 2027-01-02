// Bouts (fighting_bout.hpp): round timer, best of three, draws, hit
// reactions, and version 3 replays of whole bouts (fighting_replay.hpp).
#include "../Source/Core/fighting_replay.hpp"
#include <cassert>
#include <cstdio>
using namespace mtb::fighting;
using mtb::input::GamepadState;
static GamepadState pad(double lx,std::uint32_t b){GamepadState p;p.connected=true;p.lx=lx;p.buttons=b;return p;}
static const GamepadState idle=pad(0,0);

int main(){
 const MatchConfig c;
 // Rules validation.
 {BoutRules r;assert(valid_rules(r));r.rounds_to_win=0;assert(!valid_rules(r));r=BoutRules{};r.max_rounds=2;assert(!valid_rules(r));
  BoutState b;BoutRules bad;bad.rounds_to_win=10;assert(!start_bout(b,c,bad));}
 // Intro: nobody moves for intro_steps, then the round starts.
 {BoutState b;BoutRules r;assert(start_bout(b,c,r));
  for(unsigned i=0;i<r.intro_steps-1;++i){assert(step_bout(b,{pad(1,0),idle},c));assert(b.phase==BoutPhase::Intro);}
  assert(b.match.positions[0].x==100);
  assert(step_bout(b,{idle,idle},c)&&b.phase==BoutPhase::Fighting&&b.seconds_left()==60);}
 // Best of three: a stronger CPU wins 2-0 or 2-1 and the bout ends.
 {BoutState b;assert(start_bout(b,c,BoutRules{}));const CpuOpponent x{7,3},y{11,2};unsigned n=0;
  while(step_bout(b,{x.pad(b.match,1),y.pad(b.match,2)},c))assert(++n<200000);
  assert(b.phase==BoutPhase::Finished&&b.bout_winner==1&&b.wins[0]==2&&b.wins[1]<=1&&b.round>=2);}
 // Time out: the healthier fighter takes the round; equal health is a draw.
 {BoutRules r;r.round_seconds=2;r.intro_steps=0;BoutState b;assert(start_bout(b,c,r));
  while(b.match.positions[1].x-b.match.positions[0].x>70)step_bout(b,{pad(1,0),idle},c);
  step_bout(b,{pad(0,std::uint32_t(preview_buttons::attack)),idle},c);
  while(b.phase==BoutPhase::Fighting)step_bout(b,{idle,idle},c);
  assert(b.round_end==RoundEnd::TimeOut&&b.round_winner==1&&b.wins[0]==1);}
 {BoutRules r;r.round_seconds=1;r.intro_steps=0;r.outro_steps=1;BoutState b;assert(start_bout(b,c,r));
  unsigned draws=0;while(step_bout(b,{idle,idle},c))if(b.phase==BoutPhase::RoundOver&&b.phase_left==r.outro_steps)draws+=b.round_end==RoundEnd::Draw;
  assert(draws==r.max_rounds&&b.bout_winner==0&&b.wins[0]==0&&b.wins[1]==0&&b.round==r.max_rounds);}
 // Reactions: a jab stuns (input ignored), the special knocks down, then rising.
 {BoutRules r;r.intro_steps=0;BoutState b;assert(start_bout(b,c,r));
  while(b.match.positions[1].x-b.match.positions[0].x>70)step_bout(b,{pad(1,0),idle},c);
  step_bout(b,{pad(0,std::uint32_t(preview_buttons::attack)),idle},c);
  unsigned i=0;while(b.reaction[1].kind==Reaction::None&&i++<40)step_bout(b,{idle,idle},c);
  assert(b.reaction[1].kind==Reaction::Hitstun);
  const double x=b.match.positions[1].x;
  step_bout(b,{idle,pad(-1,0)},c);assert(b.match.positions[1].x>=x-1e-9); // stunned: cannot walk in (knockback only slides it away)
  while(b.reaction[1].kind!=Reaction::None)step_bout(b,{idle,idle},c);
  // Special: down (+forward) then attack.
  for(int k=0;k<60;++k)step_bout(b,{idle,idle},c);
  while(b.match.positions[1].x-b.match.positions[0].x>70)step_bout(b,{pad(1,0),idle},c);
  const std::uint32_t down=std::uint32_t(preview_buttons::down),fwd=std::uint32_t(preview_buttons::forward),atk=std::uint32_t(preview_buttons::attack);
  step_bout(b,{pad(0,down),idle},c);step_bout(b,{pad(0,down|fwd),idle},c);step_bout(b,{pad(0,fwd),idle},c);step_bout(b,{pad(0,fwd|atk),idle},c);
  bool wasDown=false,rose=false;
  for(int k=0;k<200;++k){step_bout(b,{idle,idle},c);wasDown|=b.reaction[1].kind==Reaction::Down;rose|=wasDown&&b.reaction[1].kind==Reaction::Rising;}
  assert(wasDown&&rose&&b.reaction[1].kind==Reaction::None);}
 // Version 3 replay of a whole bout: text round trip, verified twice, tamper found.
 {Replay r;r.bout=true;r.seed=5;r.cpu[0]=3;r.cpu[1]=2;r.fighter[0]="kestrel";r.fighter[1]="explorer";r.arena="night";
  BoutState b;assert(start_bout(b,r.config,r.rules));const CpuOpponent x{5,3},y{6,2};
  while(record_bout_step(b,r,{x.pad(b.match,1),y.pad(b.match,2)})){}
  assert(b.phase==BoutPhase::Finished&&!r.steps.empty());
  const auto text=to_text(r);assert(text.rfind("mtb-fight-replay 3 ",0)==0);
  Replay back;assert(from_text(text,back)&&back.bout&&back.fighter[0]=="kestrel"&&back.arena=="night"&&to_text(back)==text);
  BoutState v1,v2;std::vector<std::uint64_t> h1,h2;
  assert(verify_bout(back,v1,&h1)==-1&&verify_bout(back,v2,&h2)==-1&&h1==h2);
  MatchState m;assert(verify_replay(back,m)==-1);
  auto t=back;t.steps[t.rules.intro_steps+5].pads[0].lx=-1;BoutState v3;assert(verify_bout(t,v3)==long(t.rules.intro_steps+5));
  // Bad IDs and rules are rejected.
  const std::pair<const char*,const char*> bad[]={{" p1=kestrel "," p1=../x "},{" arena=night\n"," arena=Ninety-nine-characters-is-far-too-long-for-an-id\n"},{" need=2 "," need=0 "}};
  for(const auto& [from,to]:bad){
   auto s=text;const auto at=s.find(from);assert(at!=std::string::npos);
   s.replace(at,std::string(from).size(),to);Replay no;assert(!from_text(s,no));
  }
 }
 // Review corrections (each reproduced before its fix).
 {
  // 4: a landed hit interrupts the victim's move (a stunned fighter can't hit back).
  BoutRules r;r.intro_steps=0;BoutState b;assert(start_bout(b,c,r));
  while(b.match.positions[1].x-b.match.positions[0].x>70)step_bout(b,{pad(1,0),idle},c);
  const std::uint32_t atk=std::uint32_t(preview_buttons::attack);
  step_bout(b,{idle,pad(0,atk)},c);step_bout(b,{idle,idle},c);step_bout(b,{idle,idle},c);
  step_bout(b,{pad(0,atk),idle},c);
  const unsigned hp1=b.match.stage.match().roster().active_health(1)->hp;
  for(int i=0;i<30;++i)step_bout(b,{idle,idle},c);
  const unsigned hp2=b.match.stage.match().roster().active_health(2)->hp;
  assert(hp1<1000&&hp2==1000); // P2 hit first; P1's later jab was interrupted
  // 7: intro_steps=0 starts every round fighting on the first step.
  BoutState z;assert(start_bout(z,c,r));step_bout(z,{pad(1,0),idle},c);assert(z.match.positions[0].x>100);
  // 6: the timer counts simulated seconds, whatever dt is.
  MatchConfig slow=c;slow.dt=0.02;BoutRules t;t.round_seconds=1;t.intro_steps=0;BoutState d;assert(start_bout(d,slow,t));
  unsigned n=0;while(d.phase==BoutPhase::Fighting){step_bout(d,{idle,idle},slow);++n;}
  assert(n==50);
  // 5: recording stops at the replay cap, so every recording can be read back.
  BoutRules none;none.round_seconds=0;none.intro_steps=0;Replay big;big.bout=true;big.rules=none;BoutState e;assert(start_bout(e,big.config,none));
  std::size_t k=0;while(record_bout_step(e,big,{idle,idle}))++k;
  assert(big.steps.size()==max_replay_steps);Replay back;assert(from_text(to_text(big),back));
 }
 // Second review: a blocked hit gives a short block stun, not a full hitstun.
 {
  BoutRules r;r.intro_steps=0;BoutState b;assert(start_bout(b,c,r));
  while(b.match.positions[1].x-b.match.positions[0].x>70)step_bout(b,{pad(1,0),idle},c);
  const auto guard=pad(0,std::uint32_t(preview_buttons::guard));
  step_bout(b,{pad(0,std::uint32_t(preview_buttons::attack)),guard},c);
  unsigned i=0;while(b.reaction[1].kind==Reaction::None&&i++<40)step_bout(b,{idle,guard},c);
  assert(b.reaction[1].kind==Reaction::Blockstun&&b.reaction[1].left<r.hitstun_steps);
 }
 // Third review: bout 1 replays (before block stun and hashed rules) no longer
 // replay the same fight, so they are refused instead of half-verifying.
 {
  Replay r;r.bout=true;BoutState b;assert(start_bout(b,r.config,r.rules));
  const CpuOpponent x{5,3},y{6,2};for(int i=0;i<300&&record_bout_step(b,r,{x.pad(b.match,1),y.pad(b.match,2)});++i){}
  auto text=to_text(r);const auto at=text.find(" bout=");assert(at!=std::string::npos);
  text.replace(at,8," bout=1 ");Replay old;assert(!from_text(text,old));
 }
 std::puts("fighting_bout ok");
}
