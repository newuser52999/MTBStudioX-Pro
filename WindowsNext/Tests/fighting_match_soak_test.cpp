// Soak test for a whole fighting match: MatchRuntime driving RosterHealth and
// TeamElimination with random presses from both pads, in Solo, Trio and Six
// team matches, automatic and manual tag-in. Before this the match runtime had
// one hand-written test (one hit per round); this checks the bookkeeping that
// the window relies on over thousands of frames:
//  - a fighter's health only goes down, and only by what last_hit reports;
//  - last_hit is cleared every tick and only reports a hit while that team's
//    move is attacking and its attack box overlaps the opponent's hurt box,
//    at most once per move (a fighter tagging in is not hit by the same move);
//  - knocked_out is reported exactly when the fighter reaches 0, and the next
//    living fighter comes in at full health (automatic) or nobody is active
//    until select_next picks a living slot (manual);
//  - the round ends exactly when the last fighter of a team is knocked out, the
//    winner is the other team, and after that no tick changes anything.
#include "../Source/Core/fighting_match_runtime.hpp"
#include <cstdio>
#include <random>
using namespace mtb::fighting;

static int failures=0;
#define CHECK(cond) do{if(!(cond)){std::printf("FAILED line %d: %s\n",__LINE__,#cond);++failures;}}while(0)

namespace {
constexpr std::uint64_t punch=0x1000,kick=0x2000;
constexpr unsigned base_hp=300;

struct Shadow {
 std::array<std::array<unsigned,6>,2> hp{};
 std::array<std::array<bool,6>,2> alive{};
};

bool setup(MatchRuntime& m,TeamSize size,bool automatic){
 if(!m.reset(size,base_hp,automatic))return false;
 for(unsigned team=1;team<=2;++team){
  InputCommand p;p.steps.push_back({punch,0,1,0,false});
  InputCommand k;k.steps.push_back({kick,0,1,0,false});
  // Punch: short, deals the caller's amount. Kick: long, its own damage.
  if(!m.add_command(team,{1,1,p})||!m.add_command(team,{2,2,k}))return false;
  if(!m.add_move(team,{1,6,2,4,0})||!m.add_move(team,{2,14,4,9,45}))return false;
 }
 return true;
}

// Attack box of team t is object 2t-1, hurt box of team t is 2t (team t),
// laid out so team 1 reaches team 2 only when `reach1` is true and the other
// way round only when `reach2` is true.
HitboxWorld world(bool reach1,bool reach2){
 HitboxWorld w;
 const mtb::scene2d::Bounds hurt1{0,0,10,20},hurt2{20,0,10,20};
 const mtb::scene2d::Bounds att1{reach1?15.0:-40.0,5,10,5},att2{reach2?5.0:60.0,5,10,5};
 w.add({1,att1,0,true,true},1,HitboxRole::Attack);
 w.add({2,hurt1,0,true,true},1,HitboxRole::Hurt);
 w.add({3,att2,0,true,true},2,HitboxRole::Attack);
 w.add({4,hurt2,0,true,true},2,HitboxRole::Hurt);
 return w;
}

void run(unsigned seed,TeamSize size,bool automatic,unsigned& rounds_won){
 std::mt19937 rng(seed);
 MatchRuntime m;
 if(!setup(m,size,automatic)){CHECK(false);return;}
 const unsigned n=static_cast<unsigned>(size);
 Shadow s;
 for(unsigned t=0;t<2;++t)for(unsigned k=0;k<6;++k){s.hp[t][k]=k<n?base_hp:0;s.alive[t][k]=k<n;}
 std::uint64_t frame=0;
 bool ended=false;
 std::array<bool,2> hit_this_move{{false,false}};
 for(unsigned step=0;step<20000&&!ended;++step){
  ++frame;
  const bool reach1=rng()%3!=0,reach2=rng()%3!=0;
  const HitboxWorld w=world(reach1,reach2);
  // Teams take turns going first, as the window alternates which pad it reads.
  const unsigned first=1+(step&1);
  for(unsigned turn=0;turn<2&&!ended;++turn){
   const unsigned team=turn?3-first:first,opp=3-team;
   mtb::input::GamepadState pad{};pad.connected=rng()%50!=0;
   const unsigned roll=rng()%10;
   pad.buttons=roll<3?punch:roll<5?kick:roll==5?(punch|kick):0;
   const unsigned amount=10+rng()%60;
   const unsigned opp_slot=m.roster().round().active(opp);
   const bool opp_present=m.roster().active_health(opp)!=nullptr;
   const bool self_present=m.roster().active_health(team)!=nullptr;
   const unsigned opp_hp=opp_present?m.roster().active_health(opp)->hp:0;
   // A move can only start on a tick that begins with no move running.
   if(!m.attacking(team))hit_this_move[team-1]=false;
   const bool ok=m.tick(team,frame,pad,w,2*team-1,2*opp,amount);
   const HitReport hit=m.last_hit(team);
   CHECK(ok==self_present);
   if(!ok){CHECK(!hit.landed);continue;}
   if(hit.landed){
    const bool reaches=team==1?reach1:reach2;
    CHECK(reaches&&opp_present);
    CHECK(!hit_this_move[team-1]); // one hit per move, even on a tag-in
    hit_this_move[team-1]=true;
    CHECK(hit.damage<=opp_hp);
    CHECK(hit.knocked_out==(hit.damage==opp_hp));
    CHECK(hit.damage==amount||hit.damage==45||hit.damage==opp_hp);
    s.hp[opp-1][opp_slot]-=hit.damage;
    if(hit.knocked_out)s.alive[opp-1][opp_slot]=false;
   }else{
    CHECK(hit.damage==0&&!hit.knocked_out);
   }
   // Every living fighter keeps the health the shadow expects.
   for(unsigned t=1;t<=2;++t){
    const Health* h=m.roster().active_health(t);
    const unsigned slot=m.roster().round().active(t);
    if(h){CHECK(slot<n&&s.alive[t-1][slot]&&h->hp==s.hp[t-1][slot]&&h->hp>0);}
    for(unsigned k=0;k<n;++k)CHECK(m.roster().round().alive(t,k)==s.alive[t-1][k]);
   }
   unsigned left_opp=0;for(unsigned k=0;k<n;++k)left_opp+=s.alive[opp-1][k];
   const RoundState state=m.roster().round().state();
   if(!left_opp){
    CHECK(state==(opp==2?RoundState::TeamOneWins:RoundState::TeamTwoWins));
    ended=true;++rounds_won;
    break;
   }
   CHECK(state==RoundState::Fighting);
   if(hit.knocked_out){
    const Health* next=m.roster().active_health(opp);
    if(automatic){
     CHECK(next&&next->hp==base_hp);
    }else{
     CHECK(!next);
     CHECK(!m.select_next(opp,opp_slot)); // the fallen fighter cannot come back
     // Pick a random living slot.
     std::vector<unsigned> living;for(unsigned k=0;k<n;++k)if(s.alive[opp-1][k])living.push_back(k);
     const unsigned pick=living[rng()%living.size()];
     CHECK(m.select_next(opp,pick));
     CHECK(m.roster().active_health(opp)&&m.roster().active_health(opp)->hp==s.hp[opp-1][pick]);
     CHECK(!m.select_next(opp,pick)); // already in
     CHECK(!m.attacking(opp));
    }
   }else if(!automatic&&opp_present){
    // Nobody can swap a living fighter out in manual mode.
    for(unsigned k=0;k<n;++k)CHECK(!m.select_next(opp,k));
   }
  }
 }
 CHECK(ended);
 // After the round: nothing moves any more.
 const HitboxWorld w=world(true,true);
 mtb::input::GamepadState pad{};pad.connected=true;pad.buttons=punch;
 for(unsigned k=0;k<60;++k){
  ++frame;
  for(unsigned team=1;team<=2;++team){
   CHECK(!m.tick(team,frame,pad,w,2*team-1,6-2*team,50));
   CHECK(!m.last_hit(team).landed);
   CHECK(!m.select_next(team,0));
  }
 }
 for(unsigned t=0;t<2;++t)for(unsigned k=0;k<n;++k)CHECK(m.roster().round().alive(t+1,k)==s.alive[t][k]);
}
}

int main(){
 unsigned won=0,expected=0;
 for(TeamSize size:{TeamSize::Solo,TeamSize::Trio,TeamSize::Six})
  for(bool automatic:{true,false})
   for(unsigned seed=1;seed<=40;++seed){run(seed*977u+static_cast<unsigned>(size),size,automatic,won);++expected;}
 CHECK(won==expected);
 // Reset in the middle of a round gives everyone their health back.
 MatchRuntime m;CHECK(setup(m,TeamSize::Trio,true));
 const HitboxWorld w=world(true,false);
 mtb::input::GamepadState pad{};pad.connected=true;pad.buttons=kick;
 std::uint64_t frame=0;
 for(unsigned k=0;k<200&&m.roster().round().state()==RoundState::Fighting;++k){
  ++frame;pad.buttons=(k%16)==0?kick:0;
  CHECK(m.tick(1,frame,pad,w,1,4,30));
 }
 CHECK(m.roster().round().active(2)>0);
 CHECK(m.reset(TeamSize::Trio,base_hp,true));
 CHECK(!m.attacking(1)&&!m.attacking(2));
 CHECK(m.roster().round().state()==RoundState::Fighting);
 for(unsigned t=1;t<=2;++t){
  CHECK(m.roster().round().active(t)==0);
  for(unsigned k=0;k<3;++k)CHECK(m.roster().round().alive(t,k));
  CHECK(m.roster().active_health(t)&&m.roster().active_health(t)->hp==base_hp);
 }
 if(failures){std::printf("%d failed checks\n",failures);return 1;}
 std::printf("fighting_match_soak: %u rounds played to the end\n",won);
 return 0;
}
