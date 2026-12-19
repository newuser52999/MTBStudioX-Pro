// Gameplay timers end on the frame their length says, at any frame rate.
// Before, each timer subtracted dt per frame and the rounding residue kept
// some running one frame longer: at 60 Hz (the fixed rate of platformer play)
// the 0.3 s respawn protection lasted 19 frames, coyote time 0.1 s lasted 6
// airborne frames instead of 5, and the 2 s and 3 s timers ran one frame over.
#include "../Source/Core/frame_countdown.hpp"
#include "../Source/Core/stage_character_health.hpp"
#include "../Source/Core/platformer_motion.hpp"
#include "../Source/Core/stage_finishers.hpp"
#include "../Source/Core/stage_effects.hpp"
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

namespace {
int failures=0;
void check(bool ok,int id,const char* what,double rate=0,double length=0,int got=0,int want=0){
 if(ok)return;
 ++failures;
 std::fprintf(stderr,"gameplay_frame_timer_test check %d failed: %s (rate %g Hz, length %g s, frames %d, expected %d)\n",
  id,what,rate,length,got,want);
}
// Frames a timer of `length` seconds lasts at `rate` Hz: ceil(length*rate),
// with a whole number of frames exactly (60 * 0.3 = 18, not 18.0000001).
int frames_for(double length,double rate){return static_cast<int>(std::ceil(length*rate-1e-7));}

const double rates[]={30,48,50,59.94,60,72,75,90,100,120,144,165,240};
const double lengths[]={0.1,0.12,0.13,0.3,0.35,0.5,0.75,1.0,1.5,2.0,3.0,4.0,8.0,12.0};
}

int main(){
 using namespace mtb;
 // 1. The helpers.
 check(gameplay::count_down(1.0,0.25)==0.75,1,"count_down subtracts");
 check(gameplay::count_down(0.3-17.0/60.0,1.0/60.0)==0.0,2,"residue under a microsecond is done");
 check(gameplay::count_down(0.5,1.0)==0.0,3,"never negative");
 check(gameplay::count_down(2e-6,0.0)==2e-6,4,"two microseconds still running");
 check(gameplay::reached(0.3-1e-12,0.3)&&!gameplay::reached(0.29,0.3),5,"reached");

 // 2. Hit pause and respawn protection in CharacterHealth.
 for(double rate:rates)for(double length:lengths){
  if(length>60)continue;
  stage::CharacterHealth health(100,length);
  if(!health.apply_damage(1)){check(false,6,"damage refused",rate,length);continue;}
  int frames=0;
  while(health.invulnerability_remaining()>0&&frames<100000){if(!health.advance(1.0/rate))break;++frames;}
  check(frames==frames_for(length,rate),7,"hit pause length",rate,length,frames,frames_for(length,rate));
  // A second hit lands on the frame protection ends, not one later.
  stage::CharacterHealth again(100,length);
  again.apply_damage(1);
  for(int i=0;i<frames_for(length,rate);++i)again.advance(1.0/rate);
  check(again.apply_damage(1)&&again.current()==98,8,"hit on the frame protection ends",rate,length);
  stage::CharacterHealth shield(100,0);
  shield.protect(length);
  frames=0;
  while(shield.invulnerability_remaining()>0&&frames<100000){shield.advance(1.0/rate);++frames;}
  check(frames==frames_for(length,rate),9,"protect length",rate,length,frames,frames_for(length,rate));
 }
 // The two timers platformer play uses at its fixed 60 Hz.
 {
  stage::CharacterHealth h(100,0);h.protect(0.3);int f=0;
  while(h.invulnerability_remaining()>0){h.advance(1.0/60.0);++f;}
  check(f==18,10,"respawn protection is 18 frames at 60 Hz",60,0.3,f,18);
  stage::CharacterHealth p(100,0.75);p.apply_damage(5);f=0;
  while(p.invulnerability_remaining()>0){p.advance(1.0/60.0);++f;}
  check(f==45,11,"hazard hit pause is 45 frames at 60 Hz",60,0.75,f,45);
 }

 // 3. Platformer motion: coyote time, jump buffer and dash.
 for(double rate:rates)for(double length:{0.06,0.1,0.12,0.13,0.2,0.3}){
  const double dt=1.0/rate;
  platformer::Tuning tuning;tuning.coyote_seconds=length;tuning.jump_buffer_seconds=length;tuning.dash_seconds=length;
  // Coyote: set while grounded, counted down from the first airborne frame.
  platformer::Motion m;m.grounded=true;platformer::step(m,tuning,{},dt);
  m.grounded=false;int airborne=0;
  while(airborne<100000){platformer::step(m,tuning,{},dt);if(m.coyote_left<=0)break;++airborne;}
  const int coyote_want=frames_for(length,rate)-1;
  check(airborne==coyote_want,12,"coyote frames after leaving the ground",rate,length,airborne,coyote_want);
  // A jump pressed on the last coyote frame still jumps; one frame later it does not.
  for(int late=0;late<2;++late){
   platformer::Motion c;c.grounded=true;platformer::step(c,tuning,{},dt);c.grounded=false;
   for(int i=0;i<coyote_want-1+late;++i)platformer::step(c,tuning,{},dt);
   platformer::Input jump;jump.jump_pressed=true;platformer::step(c,tuning,jump,dt);
   const bool jumped=c.vy<0;
   check(jumped==(late==0),13,late?"jump one frame after coyote ends":"jump on the last coyote frame",rate,length);
  }
  // Jump buffer: pressed in the air, set on that frame, counted down after.
  platformer::Motion b;b.y=-1000;platformer::Input press;press.jump_pressed=true;
  platformer::step(b,tuning,press,dt);int buffered=0;
  while(buffered<100000){platformer::step(b,tuning,{},dt);if(b.jump_buffer_left<=0)break;++buffered;}
  const int buffer_want=frames_for(length,rate)-1;
  check(buffered==buffer_want,14,"jump buffer frames after the press",rate,length,buffered,buffer_want);
  // Dash: counted down from its first frame.
  platformer::Motion d;d.grounded=true;platformer::Input dash;dash.move=1;dash.dash_pressed=true;
  int dashing=0;platformer::step(d,tuning,dash,dt);++dashing;
  while(d.dash_left>0&&dashing<100000){platformer::step(d,tuning,{1,false,false},dt);++dashing;}
  check(dashing==frames_for(length,rate),15,"dash frames",rate,length,dashing,frames_for(length,rate));
 }
 // The default tuning at platformer play's 60 Hz.
 {
  platformer::Tuning tuning;platformer::Motion m;m.grounded=true;platformer::step(m,tuning,{},1.0/60.0);
  m.grounded=false;int airborne=0;
  while(true){platformer::step(m,tuning,{},1.0/60.0);if(m.coyote_left<=0)break;++airborne;}
  check(airborne==5,16,"default coyote is 5 airborne frames at 60 Hz",60,0.1,airborne,5);
 }

 // 4. Stage finishers: active for their duration, then their cooldown.
 for(double rate:rates)for(double length:lengths){
  if(length>100)continue;
  stage::StageFinishers finishers;stage::StageEffects effects;
  if(!finishers.add(stage::FinisherKind::Ice,0,0,length,length)){check(false,17,"finisher refused",rate,length);continue;}
  const auto id=finishers.all().front().id;
  if(!finishers.activate(id,effects)){check(false,18,"activate refused",rate,length);continue;}
  int active=0;
  while(finishers.active(id)&&active<100000){finishers.advance(1.0/rate);++active;}
  check(active==frames_for(length,rate),19,"finisher active frames",rate,length,active,frames_for(length,rate));
  int cooling=0;
  while(!finishers.activate(id,effects)&&cooling<100000){finishers.advance(1.0/rate);++cooling;}
  check(cooling==frames_for(length,rate),20,"finisher cooldown frames",rate,length,cooling,frames_for(length,rate));
 }

 // 5. Uneven frame times: a timer ends on the first frame the elapsed time
 // reaches its length, never stays negative and never ends early.
 std::mt19937 rng(20261219);
 std::uniform_real_distribution<double> step_time(0.001,0.25);
 std::uniform_real_distribution<double> length_pick(0.05,5.0);
 for(int run=0;run<2000;++run){
  const double length=length_pick(rng);
  stage::CharacterHealth h(100,length);h.apply_damage(1);
  double elapsed=0;int frame=0;bool ok=true;
  while(h.invulnerability_remaining()>0&&frame<100000){
   const double dt=step_time(rng);
   if(!h.advance(dt)){ok=false;break;}
   elapsed+=dt;++frame;
   const double left=h.invulnerability_remaining();
   if(left<0||!std::isfinite(left)){ok=false;break;}
   // Running while more than 2 microseconds short; finished once past it.
   if(left>0&&elapsed>=length+2e-6){ok=false;break;}
   if(left==0&&elapsed<length-2e-6){ok=false;break;}
  }
  check(ok,21,"uneven frame times",0,length,frame,0);
  if(!ok)break;
 }

 // 6. Refusals are unchanged.
 {
  stage::CharacterHealth h(100,1);h.apply_damage(10);
  const double before=h.invulnerability_remaining();
  check(!h.advance(-1)&&!h.advance(0.5)&&!h.advance(std::nan(""))&&h.invulnerability_remaining()==before,22,"bad dt refused untouched");
  stage::StageFinishers f;
  check(!f.advance(-1)&&!f.advance(1),23,"finisher bad dt refused");
  platformer::Motion m;m.coyote_left=0.1;platformer::step(m,{},{},-1);platformer::step(m,{},{},0.5);
  check(m.coyote_left==0.1,24,"motion bad dt ignored");
 }

 if(failures){std::fprintf(stderr,"gameplay_frame_timer_test: %d failures\n",failures);return 1;}
 std::puts("gameplay_frame_timer_test passed");
 return 0;
}
