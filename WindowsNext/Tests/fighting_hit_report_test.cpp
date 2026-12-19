// Which attack landed on a match tick (MatchRuntime::last_hit). The fighting
// preview used to guess a hit from the opponent's health going down. In a Trio
// or Six match the finishing blow brings the next fighter in at full health, so
// health went up, the hit was missed and the knocked-out fighter never slid.
#include "../Source/Core/fighting_match_runtime.hpp"
#include "../Source/Core/fighting_dynamic_hitboxes.hpp"
#include "../Source/Core/fighting_knockback.hpp"
#include <cstdio>
#include <random>
using namespace mtb::fighting;
using Arena=std::array<mtb::scene2d::Bounds,2>;

static int fail(int code,const char* what){std::printf("check %d failed: %s\n",code,what);return code;}

constexpr std::uint64_t P=0x1000;
// Same command and move as the window's preview: one press of A, a 20-frame
// move whose hitbox is out on frames 3 to 7.
static bool setup(MatchRuntime& m,TeamSize size,unsigned hp,bool automatic){
 if(!m.reset(size,hp,automatic))return false;
 for(unsigned team=1;team<=2;++team){
  InputCommand c;c.steps.push_back({P,0,1,0,false});
  if(!m.add_command(team,{1,1,c})||!m.add_move(team,{1,20,3,8}))return false;
 }
 return true;
}
static mtb::input::GamepadState pad(bool press){mtb::input::GamepadState s{};s.connected=true;s.buttons=press?P:0;return s;}
// Close enough that each attack box (reach 60) covers the other fighter.
static HitboxWorld near_world(){
 HitboxWorld w;Arena p{{{100,0,40,100},{150,0,40,100}}};build_fighter_hitboxes(p,60,w);return w;
}
static HitboxWorld far_world(){
 HitboxWorld w;Arena p{{{100,0,40,100},{500,0,40,100}}};build_fighter_hitboxes(p,60,w);return w;
}
static unsigned hp_of(const MatchRuntime& m,unsigned team){auto h=m.roster().active_health(team);return h?h->hp:0u;}

// Team 1 presses once and holds still for 25 frames (one whole move). Returns
// the reports seen and how often the old health guess would have fired.
struct Swing {int landed=0,knocked_out=0,old_guess=0;unsigned damage=0;bool ok=true;};
static Swing swing(MatchRuntime& m,std::uint64_t& frame,const HitboxWorld& w,unsigned amount){
 Swing out;
 for(int k=0;k<25;++k){
  ++frame;
  const unsigned before=hp_of(m,2);
  if(!m.tick(1,frame,pad(k==0),w,1,4,amount)){
   if(m.roster().round().state()==RoundState::Fighting)out.ok=false;
   if(m.last_hit(1).landed)out.ok=false;   // a refused tick reports nothing
   break;
  }
  const auto r=m.last_hit(1);
  if(hp_of(m,2)<before)++out.old_guess;
  if(r.landed){++out.landed;out.damage+=r.damage;if(r.knocked_out)++out.knocked_out;}
  else if(r.knocked_out||r.damage)out.ok=false;
 }
 return out;
}

int main(){
 const auto near=near_world(),far=far_world();
 // 1. Solo, 250 hp, 100 a hit: 100, 100, then 50 and a knockout.
 {
  MatchRuntime m;if(!setup(m,TeamSize::Solo,250,true))return fail(1,"setup");
  std::uint64_t f=0;
  auto a=swing(m,f,near,100);if(!a.ok||a.landed!=1||a.damage!=100||a.knocked_out)return fail(1,"first hit");
  auto b=swing(m,f,near,100);if(!b.ok||b.landed!=1||b.damage!=100||b.knocked_out)return fail(1,"second hit");
  auto c=swing(m,f,near,100);if(!c.ok||c.landed!=1||c.damage!=50||c.knocked_out!=1)return fail(1,"finishing hit takes only what was left");
  if(m.roster().round().state()!=RoundState::TeamOneWins)return fail(1,"round over");
 }
 // 2. Trio, automatic: the finishing blow on fighter 1 is reported, although
 //    the old health guess missed it (fighter 2 comes in at full health).
 {
  MatchRuntime m;if(!setup(m,TeamSize::Trio,100,true))return fail(2,"setup");
  std::uint64_t f=0;
  auto a=swing(m,f,near,100);
  if(!a.ok||a.landed!=1||a.knocked_out!=1||a.damage!=100)return fail(2,"finishing blow reported");
  if(a.old_guess!=0)return fail(2,"expected the old guess to miss it");
  if(m.roster().round().active(2)!=1||hp_of(m,2)!=100)return fail(2,"next fighter in at full health");
  auto b=swing(m,f,near,100);if(!b.ok||b.landed!=1||b.knocked_out!=1)return fail(2,"second fighter");
  auto c=swing(m,f,near,100);if(!c.ok||c.landed!=1||c.knocked_out!=1)return fail(2,"third fighter");
  if(m.roster().round().state()!=RoundState::TeamOneWins)return fail(2,"team one wins");
  // After the round: a refused tick and no report.
  ++f;if(m.tick(1,f,pad(true),near,1,4,100)||m.last_hit(1).landed)return fail(2,"no report after the round");
 }
 // 3. A whiff reports nothing; a report lasts one tick only.
 {
  MatchRuntime m;if(!setup(m,TeamSize::Solo,1000,true))return fail(3,"setup");
  std::uint64_t f=0;
  auto a=swing(m,f,far,100);if(!a.ok||a.landed)return fail(3,"whiff");
  int seen=0;
  for(int k=0;k<25;++k){++f;if(!m.tick(1,f,pad(k==0),near,1,4,100))return fail(3,"tick");seen+=m.last_hit(1).landed;}
  if(seen!=1)return fail(3,"one hit is reported on one tick");
  if(m.last_hit(2).landed)return fail(3,"the other team's report is its own");
 }
 // 4. Manual next fighter: KO reported, no one active until chosen.
 {
  MatchRuntime m;if(!setup(m,TeamSize::Trio,100,false))return fail(4,"setup");
  std::uint64_t f=0;
  auto a=swing(m,f,near,100);if(!a.ok||a.knocked_out!=1)return fail(4,"KO reported");
  if(m.roster().active_health(2))return fail(4,"nobody until chosen");
  if(!m.select_next(2,2)||hp_of(m,2)!=100)return fail(4,"choose third");
 }
 // 5. Out-of-range teams and reset.
 {
  MatchRuntime m;if(!setup(m,TeamSize::Solo,1000,true))return fail(5,"setup");
  if(m.last_hit(0).landed||m.last_hit(3).landed)return fail(5,"bad team");
  std::uint64_t f=0;
  for(int k=0;k<4;++k){++f;m.tick(1,f,pad(k==0),near,1,4,100);}   // hit lands on the fourth tick
  if(!m.last_hit(1).landed)return fail(5,"hit on the fourth tick");
  if(m.tick(0,f,pad(true),near,1,4,100)||m.tick(3,f,pad(true),near,1,4,100))return fail(5,"bad team tick");
  if(!m.last_hit(1).landed)return fail(5,"bad team tick leaves reports alone");
  if(!m.reset(TeamSize::Solo,1000,true)||m.last_hit(1).landed)return fail(5,"reset clears");
 }
 // 6. In the window: the finishing blow in a Trio makes the fighter slide.
 {
  MatchRuntime m;if(!setup(m,TeamSize::Trio,100,true))return fail(6,"setup");
  Arena p{{{100,0,40,100},{150,0,40,100}}};
  FightingKnockback k;if(!k.reset(p,640))return fail(6,"knockback");
  std::uint64_t f=0;bool slid=false;
  for(int s=0;s<25&&!slid;++s){
   HitboxWorld w;if(!build_fighter_hitboxes(p,60,w))return fail(6,"boxes");
   ++f;m.tick(1,f,pad(s==0),w,1,4,100);
   if(m.last_hit(1).landed&&!k.hit(2,p[0].x+p[0].width*.5))return fail(6,"hit");
   slid=k.slide_speed(2)>0;
  }
  if(!slid||m.roster().round().active(2)!=1)return fail(6,"knocked-out fighter slides away");
  const double x=p[1].x;
  for(int s=0;s<20;++s)if(!k.step(p,0.01))return fail(6,"step");
  if(!(p[1].x>x))return fail(6,"moved right");
 }
 // 7. Seeded random matches: the reports add up to exactly what the losing
 //    team lost, and there is one KO report per fighter knocked out.
 {
  std::mt19937 rng(20261218);
  for(int round=0;round<300;++round){
   const TeamSize sizes[]={TeamSize::Solo,TeamSize::Trio,TeamSize::Six};
   const TeamSize size=sizes[rng()%3];const unsigned count=static_cast<unsigned>(size);
   const unsigned hp=1+rng()%400;const bool automatic=rng()%2;
   MatchRuntime m;if(!setup(m,size,hp,automatic))return fail(7,"setup");
   std::uint64_t f=0;unsigned total=0,kos=0;
   for(int frame=0;frame<6000&&m.roster().round().state()==RoundState::Fighting;++frame){
    ++f;const unsigned amount=1+rng()%150;const bool press=rng()%4==0;
    if(!m.roster().active_health(2)){
     unsigned slot=0;while(slot<count&&!m.roster().round().alive(2,slot))++slot;
     if(!m.select_next(2,slot))return fail(7,"choose");
    }
    const unsigned before=hp_of(m,2);
    if(!m.tick(1,f,pad(press),rng()%5?near:far,1,4,amount))return fail(7,"tick");
    const auto r=m.last_hit(1);
    if(r.landed){
     if(r.damage>before||r.damage>amount||(r.knocked_out!=(r.damage==before)))return fail(7,"report matches the health lost");
     total+=r.damage;kos+=r.knocked_out;
    }
   }
   if(m.roster().round().state()!=RoundState::TeamOneWins)return fail(7,"match should end");
   if(kos!=count||total!=count*hp)return fail(7,"reports add up");
  }
 }
 std::puts("fighting_hit_report_test passed");
 return 0;
}
