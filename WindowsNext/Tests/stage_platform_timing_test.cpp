// Lifts reach their end, turn and come back to their start on the frame their
// speed says, at any frame rate. Before, advance_platforms added
// speed*dt/length to the lift's progress each frame, so the rounding residue
// of that sum (the one fixed for the other gameplay timers on 2026-12-19 and
// for hazards and doors on 2026-12-25) left a one-way lift a hair short of its
// end for one more frame, and a lift going back and forth turned a hair short
// of its end or start, so it never sat exactly on either.
#include "../Source/Core/stage_objects.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <random>

using namespace mtb::stage;

namespace {
int failures=0;
void check(bool ok,int id,const char* what,int rate=0,int length=0,int speed=0,long long frame=0){
 if(ok)return;
 if(++failures<=20)
  std::fprintf(stderr,"stage_platform_timing_test check %d failed: %s (rate %d Hz, length %d, speed %d, frame %lld)\n",
   id,what,rate,length,speed,frame);
}
// A lift from (10,20) along (3,4)*a, so its path is exactly 5*a long.
constexpr double sx=10,sy=20;
InteractiveStage lift(int a,double speed,bool returning){
 InteractiveStage stage;
 InteractiveObject p;p.visual.id=7;p.visual.bounds={sx,sy,48,8};p.kind=ObjectKind::Platform;
 stage.add(p);
 stage.configure_platform(7,sx,sy,sx+3.0*a,sy+4.0*a,speed,returning);
 return stage;
}
bool at_end(const InteractiveStage& s,int a){const auto& b=s.find(7)->visual.bounds;return b.x==sx+3.0*a&&b.y==sy+4.0*a;}
bool at_start(const InteractiveStage& s){const auto& b=s.find(7)->visual.bounds;return b.x==sx&&b.y==sy;}
const int rates[]={24,30,48,50,60,75,90,120,144,240};
const int scales[]={1,2,3,5,8,10,20,40};  // lengths 5..200
}

int main(){
 // 1. One-way: exactly at its end from frame ceil(length*rate/speed), never
 // before, and still there two frames later.
 for(int rate:rates)for(int a:scales)for(int speed=20;speed<=400;speed+=20){
  auto stage=lift(a,speed,false);const double dt=1.0/rate;const long long length=5LL*a;
  const long long arrive=(length*rate+speed-1)/speed;
  for(long long k=1;k<=arrive+2;++k){
   stage.advance_platforms(dt);
   const double p=stage.find(7)->progress;
   check(at_end(stage,a)==(k>=arrive),1,"one-way lift at its end on its frame",rate,int(length),speed,k);
   check((p==1.0)==(k>=arrive),2,"one-way progress exactly 1 on its frame",rate,int(length),speed,k);
   check(p>=0&&p<=1,3,"one-way progress stays in 0..1",rate,int(length),speed,k);
  }
 }

 // 2. Back and forth for three round trips: on every frame where the whole
 // distance travelled is a whole number of lengths, the lift sits exactly on
 // its end (odd) or its start (even), and progress stays in 0..2.
 for(int rate:rates)for(int a:scales)for(int speed=20;speed<=400;speed+=20){
  auto stage=lift(a,speed,true);const double dt=1.0/rate;const long long length=5LL*a;
  const long long unit=length*rate,frames=(6*unit)/speed+2;
  for(long long k=1;k<=frames;++k){
   stage.advance_platforms(dt);
   const double p=stage.find(7)->progress;
   check(p>=0&&p<2,4,"returning progress stays in 0..2",rate,int(length),speed,k);
   const long long travelled=k*speed;
   if(travelled%unit)continue;
   if((travelled/unit)%2)check(at_end(stage,a)&&p==1.0,5,"returning lift exactly at its end",rate,int(length),speed,k);
   else check(at_start(stage)&&p==0.0,6,"returning lift exactly back at its start",rate,int(length),speed,k);
  }
 }

 // 3. The reported cases counted directly: 100 px at 60 px/s at 60 Hz is at
 // its end on frame 100; 40 px at 120 px/s at 30 Hz turns on frame 10 and is
 // home on frame 20.
 {
  auto stage=lift(20,60,false);int n=0;
  while(!at_end(stage,20)&&n<1000){stage.advance_platforms(1.0/60);++n;}
  check(n==100,7,"100 px at 60 px/s at 60 Hz arrives on frame 100",60,100,60,n);
 }
 {
  auto stage=lift(8,120,true);
  for(int k=1;k<=20;++k){
   stage.advance_platforms(1.0/30);
   if(k==10)check(at_end(stage,8),8,"40 px at 120 px/s turns on frame 10",30,40,120,k);
   if(k==20)check(at_start(stage),9,"and is home on frame 20",30,40,120,k);
  }
 }

 // 4. An hour back and forth at 60 Hz: 200 px at 100 px/s is a 4 s round
 // trip, and the lift is exactly home at every one of them.
 {
  auto stage=lift(40,100,true);int missed=0;
  for(long long k=1;k<=60LL*3600;++k){
   stage.advance_platforms(1.0/60);
   if(k%240==0&&!(at_start(stage)&&stage.find(7)->progress==0.0))++missed;
   if(k%240==120&&!at_end(stage,40))++missed;
  }
  check(missed==0,10,"an hour at 60 Hz: home and at the end on every round trip",60,200,100,missed);
 }

 // 5. Uneven frame times in 1/240 s ticks: wherever a frame ends on a tick
 // where the distance travelled is a whole number of lengths, the lift is
 // exactly at the end or the start.
 {
  std::mt19937 rng(20261225);std::uniform_int_distribution<int> ticks(1,8),pick_a(0,7),pick_s(1,20);
  for(int run=0;run<300;++run){
   const int a=scales[pick_a(rng)],speed=20*pick_s(rng);const long long unit=5LL*a*240;
   auto stage=lift(a,speed,run%2==0);long long total=0;
   while(total*speed<4*unit){
    const int t=ticks(rng);total+=t;stage.advance_platforms(t/240.0);
    const long long travelled=total*speed;
    if(travelled%unit)continue;
    const long long legs=travelled/unit;
    if(run%2)check(at_end(stage,a),11,"uneven steps: one-way lift at its end",240,5*a,speed,total);
    else if(legs%2)check(at_end(stage,a),12,"uneven steps: lift at its end",240,5*a,speed,total);
    else check(at_start(stage),13,"uneven steps: lift back at its start",240,5*a,speed,total);
   }
  }
 }

 // 6. What did not change: a lift between ends moves by its speed, a
 // zero-length path stays put, a disabled lift stays put, refused steps
 // change nothing, and a progress loaded at exactly 2 or past it is home.
 {
  auto stage=lift(20,60,true);stage.advance_platforms(0.25);stage.advance_platforms(0.25);
  check(std::fabs(stage.find(7)->progress-0.3)<1e-12,14,"half a second at 60 px/s is 0.3 of 100 px");
  const auto before=*stage.find(7);
  check(!stage.advance_platforms(-0.1)&&!stage.advance_platforms(0.3)&&!stage.advance_platforms(std::nan("")),15,"refused steps are refused");
  check(stage.find(7)->progress==before.progress&&stage.find(7)->visual.bounds.x==before.visual.bounds.x,16,"refused steps change nothing");
 }
 {
  InteractiveStage stage;InteractiveObject p;p.visual.id=7;p.visual.bounds={sx,sy,48,8};p.kind=ObjectKind::Platform;stage.add(p);
  stage.configure_platform(7,sx,sy,sx,sy,50,true);
  for(int i=0;i<100;++i)stage.advance_platforms(1.0/60);
  check(at_start(stage)&&stage.find(7)->progress==0,17,"a zero-length path stays put");
 }
 {
  auto stage=lift(20,60,true);auto saved=*stage.find(7);saved.progress=2.0;
  check(stage.reset_platform(saved),18,"progress 2 is accepted");
  stage.advance_platforms(1.0/60);
  check(std::fabs(stage.find(7)->progress-0.01)<1e-12,19,"a lift loaded at 2 carries on from home");
  saved.progress=2-1e-12;stage.reset_platform(saved);stage.advance_platforms(0);
  check(stage.find(7)->progress==0&&at_start(stage),20,"a hair under 2 is home");
 }
 {
  auto stage=lift(20,60,false);
  check(!stage.advance_platforms(2.5)&&stage.find(7)->progress==0,21,"a long step is refused");
  for(int i=0;i<200;++i)stage.advance_platforms(1.0/60);
  check(at_end(stage,20),22,"one-way lift stays at its end");
 }

 if(failures){std::fprintf(stderr,"stage_platform_timing_test: %d failed checks\n",failures);return 1;}
 std::puts("stage_platform_timing_test passed");
 return 0;
}
