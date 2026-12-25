// Doors let the player through, open fully and shut on the frame their speed
// says, at any frame rate. Before, advance_doors added speed*dt to the door's
// progress each frame and door_passable compared it with 0.95, so the rounding
// residue of that sum (the one fixed for the other gameplay timers on
// 2026-12-19) put 109 of 1,200 speed and rate pairs a frame late: at 24 Hz a
// door opening at 1 a second reached full on frame 25 instead of 24, and at
// 0.1 a second it let the player through on frame 229 instead of 228.
#include "../Source/Core/stage_objects.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>

using namespace mtb::stage;

namespace {
int failures=0;
void check(bool ok,int id,const char* what,int rate=0,int speed_tenths=0,long long frame=0){
 if(ok)return;
 if(++failures<=20)
  std::fprintf(stderr,"stage_door_timing_test check %d failed: %s (rate %d Hz, speed %d/10, frame %lld)\n",
   id,what,rate,speed_tenths,frame);
}
InteractiveStage door(double speed){
 InteractiveStage stage;
 InteractiveObject d;d.visual.id=3;d.visual.bounds={0,0,16,64};d.kind=ObjectKind::Door;
 stage.add(d);
 stage.configure_door(3,false,0,speed);
 return stage;
}
const int rates[]={24,30,40,48,50,60,72,75,90,100,120,144,165,240};
// Whole frames, in exact integer arithmetic, for a door moving speed_tenths/10
// of its travel a second at rate Hz to cover `hundredths`/100 of it.
long long frames_to(int hundredths,int rate,int speed_tenths){
 const long long need=static_cast<long long>(hundredths)*rate;  // n*speed_tenths*10 >= hundredths*rate
 const long long per=static_cast<long long>(speed_tenths)*10;
 return (need+per-1)/per;
}
}

int main(){
 // 1. Opening from shut: passable from frame ceil(0.95/step), fully open
 // (exactly 1) from frame ceil(1/step), never before, at every rate and speed
 // from 0.1 to 10 a second.
 for(int rate:rates)for(int s=1;s<=100;++s){
  auto stage=door(s/10.0);const double dt=1.0/rate;
  stage.set_door_open(3,true);
  const long long pass=frames_to(95,rate,s),full=frames_to(100,rate,s);
  for(long long k=1;k<=full+2;++k){
   stage.advance_doors(dt);
   const double p=stage.find(3)->door_progress;
   check(stage.door_passable(3)==(k>=pass),1,"opening door passable on its frame",rate,s,k);
   check((p==1.0)==(k>=full),2,"opening door fully open on its frame",rate,s,k);
   check(p>=0&&p<=1,3,"progress stays in 0..1",rate,s,k);
  }
 }

 // 2. Shutting from fully open: still passable while it has moved no more
 // than 0.05, and exactly 0 from frame ceil(1/step).
 for(int rate:rates)for(int s=1;s<=100;++s){
  auto stage=door(s/10.0);const double dt=1.0/rate;
  stage.set_door_open(3,true);
  for(int i=0;i<100000&&stage.find(3)->door_progress<1;++i)stage.advance_doors(dt);
  stage.set_door_open(3,false);
  // passable while k*step <= 0.05, i.e. k*speed_tenths*10 <= 5*rate
  const long long last_pass=(5LL*rate)/(s*10LL),shut=frames_to(100,rate,s);
  for(long long k=1;k<=shut+2;++k){
   stage.advance_doors(dt);
   const double p=stage.find(3)->door_progress;
   check(stage.door_passable(3)==(k<=last_pass),4,"shutting door blocks on its frame",rate,s,k);
   check((p==0.0)==(k>=shut),5,"shutting door fully shut on its frame",rate,s,k);
   check(p>=0&&p<=1,6,"progress stays in 0..1",rate,s,k);
  }
 }

 // 3. The two reported cases, counted directly.
 {
  auto stage=door(1.0);stage.set_door_open(3,true);int n=0;
  while(stage.find(3)->door_progress<1&&n<1000){stage.advance_doors(1.0/24);++n;}
  check(n==24,7,"1 a second at 24 Hz is fully open on frame 24",24,10,n);
  auto slow=door(0.1);slow.set_door_open(3,true);n=0;
  while(!slow.door_passable(3)&&n<10000){slow.advance_doors(1.0/24);++n;}
  check(n==228,8,"0.1 a second at 24 Hz lets the player through on frame 228",24,1,n);
 }

 // 4. Opening and shutting over and over for an hour at 60 Hz, a toggle every
 // 0.75 s: each half-cycle takes the same number of frames, so nothing drifts.
 {
  auto stage=door(2.0);bool open=false;int frame_in=0,passable_frames_first=-1;bool ok=true;
  for(long long k=0;k<60LL*3600;++k){
   if(k%45==0){open=!open;stage.set_door_open(3,open);frame_in=0;}
   stage.advance_doors(1.0/60);++frame_in;
   if(open&&frame_in==29){if(passable_frames_first<0)passable_frames_first=stage.door_passable(3);ok=ok&&stage.door_passable(3);}
   if(open&&frame_in==28)ok=ok&&!stage.door_passable(3);
   if(!open&&frame_in==30)ok=ok&&stage.find(3)->door_progress==0.0;
  }
  check(ok&&passable_frames_first==1,9,"an hour of toggling at 60 Hz keeps every frame count",60,20);
 }

 // 5. Uneven frame times in 1/240 s ticks: once the door has moved its full
 // travel in whole ticks it is fully open, and never before 0.95 of it.
 {
  std::mt19937 rng(20261225);std::uniform_int_distribution<int> ticks(1,8);
  for(int run=0;run<500;++run){
   const int s=1+static_cast<int>(rng()%100);auto stage=door(s/10.0);stage.set_door_open(3,true);
   long long total=0;const long long pass=frames_to(95,240,s),full=frames_to(100,240,s);
   for(int i=0;i<100000&&total<full+8;++i){
    const int t=ticks(rng);total+=t;stage.advance_doors(t/240.0);
    check(stage.door_passable(3)==(total>=pass),10,"uneven steps: passable once 0.95 is covered",240,s,total);
    check((stage.find(3)->door_progress==1.0)==(total>=full),11,"uneven steps: fully open once covered",240,s,total);
   }
  }
 }

 // 6. Locked and disabled doors stay impassable however far they are open;
 // a bad step is refused and changes nothing.
 {
  InteractiveStage stage;
  InteractiveObject d;d.visual.id=4;d.visual.bounds={0,0,16,64};d.kind=ObjectKind::Door;stage.add(d);
  check(stage.configure_door(4,true,99,2),12,"locked door configured");
  check(!stage.set_door_open(4,true),13,"a locked door does not open");
  for(int i=0;i<60;++i)stage.advance_doors(1.0/60);
  check(!stage.door_passable(4)&&stage.find(4)->door_progress==0,14,"a locked door stays shut");
  check(stage.unlock_door(4,99)&&stage.set_door_open(4,true),15,"unlocked door opens");
  for(int i=0;i<30;++i)stage.advance_doors(1.0/60);
  check(stage.door_passable(4)&&stage.find(4)->door_progress==1.0,16,"unlocked door open on frame 30 at 2 a second");
  stage.set_enabled(4,false);
  check(!stage.door_passable(4),17,"a disabled door blocks");
  stage.set_enabled(4,true);
  check(!stage.advance_doors(-0.01)&&!stage.advance_doors(0.3)&&!stage.advance_doors(std::nan(""))&&
        stage.find(4)->door_progress==1.0,18,"a bad step is refused and changes nothing");
 }

 if(failures){std::fprintf(stderr,"stage_door_timing_test: %d failure(s)\n",failures);return 1;}
 std::puts("stage_door_timing_test passed");
 return 0;
}
