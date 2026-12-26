// Survival Horror stalker (SurvivalPlay): once the player slips out of sight
// it searches for SurvivalPlay::give_up seconds (6 s), then stops. The level
// steps at a fixed 60 Hz, so that is exactly 360 steps. The old check summed
// dt and compared with `>`; 360 steps of 1/60 add up to 5.999999999999984, so
// it searched a 361st step. Seeing the player again starts the six seconds
// over, and after giving up it stays where it is.
#include "../Source/Core/survival_play.hpp"
#include <cmath>
#include <cstdio>
#include <limits>
using mtb::survival::SurvivalInput;
using mtb::survival::SurvivalPlay;
static const double step_dt=1.0/60.0;
static const int give_up_steps=360;
#define CHECK(n,cond) do{if(!(cond)){std::printf("stalker give-up check %d failed: stalker %.3f,%.3f chasing %d lost %.17g\n",n,game.stalker().x,game.stalker().y,game.stalker().chasing?1:0,game.stalker().lost_time);return n;}}while(0)

// In the east wing, two metres from where the stalker waits, nothing between.
static void show(SurvivalPlay& game,double x=17.5,double y=8.5){game.teleport(x,y);}
// In the hall, far out of range.
static void hide(SurvivalPlay& game){game.teleport(1.5,1.5);}
// Fixed steps until the stalker stops chasing; returns how many it took.
static int steps_until_give_up(SurvivalPlay& game,int limit=2000){
 int n=0;
 while(game.stalker().chasing&&n<limit){if(!game.step(step_dt,SurvivalInput{}))return -1;++n;}
 return n;
}

int main(){
 SurvivalPlay game;
 static_assert(SurvivalPlay::give_up==6.0,"the test counts 360 steps at 60 Hz");

 // 1-3. Seen once, then hidden: gives up on exactly the 360th step, not the
 // 361st, and the time it searched is six seconds to the microsecond.
 show(game);
 CHECK(1,game.step(step_dt,{})&&game.stalker().chasing);
 hide(game);
 for(int i=0;i<give_up_steps-1;++i)game.step(step_dt,{});
 CHECK(2,game.stalker().chasing);
 game.step(step_dt,{});
 CHECK(3,!game.stalker().chasing&&std::fabs(game.stalker().lost_time-6.0)<1e-6);

 // 4. It walked to where it last saw the player and stays there once it has
 // given up, however long the player stays away.
 {
  const double x=game.stalker().x,y=game.stalker().y;
  CHECK(4,std::fabs(x-17.5)<0.02&&std::fabs(y-8.5)<0.02);
  for(int i=0;i<600;++i)game.step(step_dt,{});
  CHECK(5,!game.stalker().chasing&&game.stalker().x==x&&game.stalker().y==y);
 }

 // 6-8. Seeing the player again part way through starts the search over.
 game.reset();
 show(game);game.step(step_dt,{});hide(game);
 for(int i=0;i<200;++i)game.step(step_dt,{});
 CHECK(6,game.stalker().chasing&&std::fabs(game.stalker().lost_time-200*step_dt)<1e-9);
 show(game,18.8,5.0);game.step(step_dt,{});
 CHECK(7,game.stalker().chasing&&game.stalker().lost_time==0);
 hide(game);
 CHECK(8,steps_until_give_up(game)==give_up_steps);

 // 9-11. Through update() at callers' frame rates. 30, 60 and 120 Hz divide
 // the 60 Hz step exactly, so the give-up lands on a known call.
 for(const int hz:{30,60,120}){
  game.reset();
  show(game);
  int calls=0;
  while(!game.stalker().chasing&&calls<10){game.update(1.0/hz,{});++calls;}
  CHECK(9,game.stalker().chasing);
  hide(game);
  const int expected=give_up_steps*hz/60;
  // A partly used call at 120 Hz could leave the stalker still chasing on
  // the call after its sighting step; counting from here covers that.
  calls=0;
  while(game.stalker().chasing&&calls<5000){game.update(1.0/hz,{});++calls;}
  CHECK(10,calls==expected);
  CHECK(11,std::fabs(game.stalker().lost_time-6.0)<1e-6);
 }

 // 12-13. Rates that do not divide the step (59.94, 75, 144 Hz) and an uneven
 // one: the search is always 360 steps, so six seconds of searching.
 for(const double hz:{59.94,75.0,144.0,0.0}){
  game.reset();
  show(game);
  int frame=0;
  const auto frame_time=[&]{return hz>0?1.0/hz:(frame%3==0?0.011:frame%3==1?0.023:0.0161);};
  while(!game.stalker().chasing&&frame<20){game.update(frame_time(),{});++frame;}
  hide(game);
  double searched=0;
  while(game.stalker().chasing&&frame<20000){const double t=frame_time();game.update(t,{});searched+=t;++frame;}
  CHECK(12,!game.stalker().chasing&&std::fabs(game.stalker().lost_time-6.0)<1e-6);
  // Caller time spent searching: six seconds, give or take one caller frame
  // and one 60 Hz step of accumulator carry-over.
  CHECK(13,searched>6.0-step_dt-0.03&&searched<6.0+step_dt+0.03);
 }

 // 14. A bad frame time is refused and leaves the search where it was.
 game.reset();
 show(game);game.step(step_dt,{});hide(game);
 for(int i=0;i<100;++i)game.step(step_dt,{});
 {
  const double before=game.stalker().lost_time;
  const bool refused=!game.update(std::numeric_limits<double>::quiet_NaN(),{})&&!game.update(-1.0,{});
  CHECK(14,refused&&game.stalker().chasing&&game.stalker().lost_time==before);
 }

 std::puts("survival stalker give-up: all checks passed");
 return 0;
}
