// Switching hazards (spikes, flames: on for a while, off for a while) switch
// on the frame their periods say, at any frame rate and for as long as the
// stage runs. Before, advance_hazards added dt to the phase each frame and
// compared it with the on period, and the rounding residue of that sum put
// 566 of 1,232 period and rate pairs a frame early or late: a 0.25 s spike at
// 30 Hz was on 7 frames each cycle instead of 8, and at 60 Hz a 0.5 s one
// stayed on 31 frames the first time.
#include "../Source/Core/stage_objects.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

using namespace mtb::stage;

namespace {
int failures=0;
void check(bool ok,int id,const char* what,double rate=0,int on=0,int off=0,long long tick=0){
 if(ok)return;
 if(++failures<=20)
  std::fprintf(stderr,"stage_hazard_cycle_timing_test check %d failed: %s (rate %g Hz, on %d, off %d frames, tick %lld)\n",
   id,what,rate,on,off,tick);
}
InteractiveStage spike(double on,double off,double phase=0){
 InteractiveStage stage;
 InteractiveObject h;h.visual.id=7;h.visual.bounds={0,0,32,16};h.kind=ObjectKind::Hazard;
 stage.add(h);
 stage.configure_hazard(7,40,on,off,phase);
 return stage;
}
const double rates[]={30,48,50,60,72,90,100,120,144,165,240};
}

int main(){
 const mtb::scene2d::Bounds feet{4,4,8,8};

 // 1. Periods of whole frames: after tick k the hazard is on exactly when
 // k mod (on+off) < on, over 20 cycles, at every rate. Damage follows.
 for(double rate:rates)for(int on=1;on<=40;on+=3)for(int off=1;off<=40;off+=5){
  const double dt=1.0/rate;
  auto stage=spike(on/rate,off/rate);
  bool same=true,damage=true;long long first=0;
  for(long long k=1;k<=20LL*(on+off);++k){
   if(!stage.advance_hazards(dt)){same=false;first=k;break;}
   const bool want=k%(on+off)<on;
   if(stage.hazard_active(7)!=want&&same){same=false;first=k;}
   if((stage.hazard_damage(7,feet,dt)>0)!=want)damage=false;
  }
  check(same,1,"on and off on the frames the periods say",rate,on,off,first);
  check(damage,2,"damage only on the frames it is on",rate,on,off);
 }

 // 2. The two cases from the report, counted per cycle.
 {
  auto stage=spike(0.25,0.75);
  for(int c=0;c<10;++c){int lit=0;for(int k=0;k<30;++k){stage.advance_hazards(1.0/30);lit+=stage.hazard_active(7);}
   check(lit==8,3,"0.25 s on at 30 Hz is 8 frames each cycle",30,8,22,c);}
  auto half=spike(0.5,0.5);
  int lit=0;for(int k=0;k<60;++k){half.advance_hazards(1.0/60);lit+=half.hazard_active(7);}
  check(lit==30,4,"0.5 s on at 60 Hz is 30 frames the first time",60,30,30);
 }

 // 3. An hour at play mode's fixed 60 Hz: no drift.
 {
  const int on=27,off=93;  // 0.45 s on, 1.55 s off
  auto stage=spike(on/60.0,off/60.0);
  bool same=true;long long first=0;
  for(long long k=1;k<=60LL*3600;++k){
   stage.advance_hazards(1.0/60);
   if(stage.hazard_active(7)!=(k%(on+off)<on)){same=false;first=k;break;}
  }
  check(same,5,"an hour at 60 Hz stays on the frame",60,on,off,first);
 }

 // 4. Uneven frame times, each a whole number of 1/240 s ticks: the state
 // always matches the exact tick count.
 {
  std::mt19937 rng(20261225);
  for(int run=0;run<500;++run){
   const int on=1+int(rng()%120),off=1+int(rng()%120);
   auto stage=spike(on/240.0,off/240.0);
   long long ticks=0;bool same=true;
   for(int f=0;f<400;++f){
    const int n=1+int(rng()%8);ticks+=n;
    stage.advance_hazards(n/240.0);
    if(stage.hazard_active(7)!=(ticks%(on+off)<on)){same=false;break;}
   }
   check(same,6,"uneven frames land on the exact tick",240,on,off,ticks);
  }
 }

 // 5. A phase loaded from a project past one cycle, or a hair under the end
 // of one, reads as its place in the cycle; the next step brings it inside.
 {
  std::vector<InteractiveObject> items;
  InteractiveObject h;h.visual.id=7;h.visual.bounds={0,0,32,16};h.kind=ObjectKind::Hazard;
  h.damage_per_second=40;h.active_period=1;h.inactive_period=1;
  h.phase=5.5;items.push_back(h);
  InteractiveStage stage;
  check(stage.replace_all(items),7,"a loaded phase of several cycles is accepted");
  check(!stage.hazard_active(7),8,"5.5 s into 1 s on, 1 s off is off");
  check(stage.advance_hazards(0.25)&&stage.find(7)->phase>=0&&stage.find(7)->phase<2&&
        std::abs(stage.find(7)->phase-1.75)<1e-12,9,"one step brings the phase inside the cycle");
  check(!stage.hazard_active(7),10,"still off at 1.75 s");
  check(stage.advance_hazards(0.25)&&stage.find(7)->phase==0&&stage.hazard_active(7),11,"on again at the start of the cycle");
  items[0].phase=4.25;InteractiveStage again;
  check(again.replace_all(items)&&again.hazard_active(7),12,"4.25 s is on");
  items[0].phase=2-1e-12;InteractiveStage seam;
  check(seam.replace_all(items)&&seam.hazard_active(7),13,"a hair under a whole cycle is the next cycle's start");
  items[0].phase=1-1e-12;InteractiveStage edge;
  check(edge.replace_all(items)&&!edge.hazard_active(7),14,"a hair under the on period is off");
 }

 // 6. Always on, switched off, and refused steps.
 {
  auto always=spike(0,0);
  bool on=true;for(int k=0;k<500;++k){always.advance_hazards(1.0/60);on=on&&always.hazard_active(7);}
  check(on,15,"a hazard with no periods is always on");
  auto stage=spike(0.5,0.5);
  stage.set_hazard_enabled(7,false);
  check(!stage.hazard_active(7)&&stage.hazard_damage(7,feet,1.0/60)==0,16,"a switched-off hazard does nothing");
  stage.set_hazard_enabled(7,true);
  stage.advance_hazards(0.1);
  const double before=stage.find(7)->phase;
  check(!stage.advance_hazards(-0.01)&&!stage.advance_hazards(0.3)&&!stage.advance_hazards(std::nan(""))&&
        stage.find(7)->phase==before,17,"a bad step is refused and changes nothing");
 }

 if(failures){std::fprintf(stderr,"stage_hazard_cycle_timing_test: %d failure(s)\n",failures);return 1;}
 std::puts("stage_hazard_cycle_timing_test passed");
 return 0;
}
