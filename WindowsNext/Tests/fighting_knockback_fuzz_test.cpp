// Randomised fighting preview loop for walking (fighting_movement.hpp) and hit
// knockback (fighting_knockback.hpp), driven the way main.cpp drives them:
// move_fighters, then FightingKnockback::step, then any hits of the frame.
// fighting_knockback_test pins single cases; this runs thousands of rounds in
// arenas of whole and fractional widths, with fighters of different widths,
// random pads (disconnected, NaN and out-of-range sticks mixed in), hits from
// either side at any speed, hits while already sliding, and fighters starting
// against a wall or touching each other. Both fighters stay on the floor
// (y = 0), as in the preview. Every frame it checks:
//  - both calls succeed and positions stay finite, inside the arena;
//  - the fighters never pass or overlap (once apart, the gap from the left
//    fighter's x to the right one's is at least the left fighter's width);
//  - no jump: a fighter moves at most its walk plus its slide for the frame;
//  - a fighter that neither walks nor slides does not move at all;
//  - a slide only slows (never speeds up or turns) until the next hit, and
//    dies away within the time friction allows;
//  - the y of both fighters never changes.
#include "../Source/Core/fighting_knockback.hpp"
#include "../Source/Core/fighting_movement.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <random>

using namespace mtb::fighting;
using Arena=std::array<mtb::scene2d::Bounds,2>;

namespace {

[[noreturn]] void fail(const char* what,std::uint32_t seed,int frame){
 std::fprintf(stderr,"fighting_knockback_fuzz: %s (seed %u, frame %d)\n",what,seed,frame);
 std::abort();
}

mtb::input::GamepadState random_pad(std::mt19937& rng){
 mtb::input::GamepadState pad;
 std::uniform_int_distribution<int> kind(0,19);
 const int k=kind(rng);
 pad.connected=k!=0;
 if(k==1)pad.lx=std::numeric_limits<double>::quiet_NaN();
 else if(k==2)pad.lx=std::numeric_limits<double>::infinity()*(rng()%2?1:-1);
 else if(k==3)pad.lx=std::uniform_real_distribution<double>(-3,3)(rng);  // out of range
 else if(k<9)pad.lx=0;                                                    // let go
 else if(k<12)pad.lx=std::uniform_real_distribution<double>(-.2,.2)(rng); // dead zone edge
 else pad.lx=std::uniform_real_distribution<double>(-1,1)(rng);
 return pad;
}

// Frames a slide of `speed` needs to fall under the rest speed, plus slack.
int frames_to_rest(double speed,double dt){
 if(speed<FightingKnockback::rest)return 1;
 return (int)std::ceil(std::log(speed/FightingKnockback::rest)/(FightingKnockback::friction*dt))+2;
}

void run_round(std::uint32_t seed){
 std::mt19937 rng(seed);
 auto real=[&](double a,double b){return std::uniform_real_distribution<double>(a,b)(rng);};
 const double width=rng()%3==0?std::floor(real(120,2000)):real(120,2000);
 std::array<double,2> w{{rng()%4==0?real(5,60):40,rng()%4==0?real(5,60):40}};
 const double dt=rng()%3==0?0.01:real(.001,.05);
 const double walk=rng()%5==0?0:real(20,600);
 // Start apart, sometimes touching, sometimes against a wall.
 const unsigned first_left=rng()%2;
 const unsigned l=first_left,r=1-l;
 Arena p{};
 for(unsigned i=0;i<2;++i)p[i]={0,0,w[i],100};
 const double room=width-w[l]-w[r];
 const int place=rng()%5;
 double lx=place==0?0:real(0,room);
 double gap=place==1?0:real(0,room-lx);
 if(place==2){lx=room;gap=0;}                // both against the right wall
 p[l].x=lx;p[r].x=lx+w[l]+gap;
 if(p[r].x>width-w[r])p[r].x=width-w[r];
 if(p[r].x-p[l].x<w[l])p[l].x=p[r].x-w[l];
 FightingKnockback k;
 if(!k.reset(p,width))fail("reset refused",seed,-1);
 std::array<double,2> last_speed{{0,0}};
 std::array<int,2> since_hit{{0,0}};
 std::array<double,2> hit_speed{{0,0}};
 const int frames=200+rng()%600;
 for(int f=0;f<frames;++f){
  std::array<mtb::input::GamepadState,2> pads{random_pad(rng),random_pad(rng)};
  // Hold a pad for a while sometimes, so walks push into walls and the other fighter.
  if(rng()%3==0){pads[0].connected=true;pads[0].lx=(rng()%2?1:-1);}
  const Arena before=p;
  std::array<double,2> slide{{std::abs(k.slide_speed(1)),std::abs(k.slide_speed(2))}};
  if(!move_fighters(p,pads,width,walk,dt))fail("move_fighters refused",seed,f);
  if(!k.step(p,dt))fail("step refused",seed,f);
  for(unsigned i=0;i<2;++i){
   if(!std::isfinite(p[i].x))fail("position not finite",seed,f);
   if(p[i].x<0||p[i].x>width-w[i]+1e-9)fail("fighter left the arena",seed,f);
   if(p[i].y!=0||p[i].width!=w[i]||p[i].height!=100)fail("size or y changed",seed,f);
   const double moved=std::abs(p[i].x-before[i].x);
   const double axis=fighter_walk_axis(pads[i]);
   if(moved>std::abs(axis)*walk*dt+slide[i]*dt+1e-6)fail("fighter jumped",seed,f);
   if(axis==0&&slide[i]==0&&p[i].x!=before[i].x)fail("idle fighter moved",seed,f);
  }
  if(p[r].x-p[l].x<w[l]-1e-9)fail("fighters overlap or passed",seed,f);
  for(unsigned i=0;i<2;++i){
   const double s=k.slide_speed(i+1);
   if(!std::isfinite(s))fail("slide speed not finite",seed,f);
   if(last_speed[i]==0&&s!=0)fail("slide started without a hit",seed,f);
   if(last_speed[i]!=0&&(std::abs(s)>std::abs(last_speed[i])||s*last_speed[i]<0))fail("slide sped up or turned",seed,f);
   if(s!=0&&++since_hit[i]>frames_to_rest(hit_speed[i],dt))fail("slide never stopped",seed,f);
   last_speed[i]=s;
  }
  // Hits of this frame, from where the attacker now stands.
  if(rng()%12==0){
   const unsigned team=1+rng()%2;
   const auto& a=p[2-team];
   double attacker=a.x+a.width*.5;
   if(rng()%10==0)attacker=p[team-1].x+p[team-1].width*.5;  // dead centre
   const double speed=rng()%6==0?real(0,10000):rng()%5==0?FightingKnockback::default_speed:real(0,2000);
   if(!k.hit(team,attacker,speed))fail("hit refused",seed,f);
   const double s=k.slide_speed(team);
   const double centre=p[team-1].x+p[team-1].width*.5;
   if(std::abs(s)!=speed||(speed>0&&(s>0)!=(centre>=attacker)))fail("hit slide speed or side wrong",seed,f);
   last_speed[team-1]=s;since_hit[team-1]=0;hit_speed[team-1]=speed;
  }
 }
 // With no more hits or walking, every slide stops and both stay put.
 std::array<mtb::input::GamepadState,2> idle{};
 const int settle=frames_to_rest(std::max(hit_speed[0],hit_speed[1]),dt);
 for(int f=0;f<settle&&k.sliding();++f){
  if(!move_fighters(p,idle,width,walk,dt)||!k.step(p,dt))fail("settle step refused",seed,frames+f);
 }
 if(k.sliding())fail("still sliding after settling",seed,frames);
 const Arena still=p;
 for(int f=0;f<20;++f){
  if(!move_fighters(p,idle,width,walk,dt)||!k.step(p,dt))fail("rest step refused",seed,frames+f);
  if(p[0].x!=still[0].x||p[1].x!=still[1].x)fail("fighter drifted at rest",seed,frames+f);
 }
}

} // namespace

int main(){
 for(std::uint32_t seed=1;seed<=4000;++seed)run_round(seed);
 std::puts("fighting_knockback_fuzz_test: 4000 rounds passed");
 return 0;
}
