// Stage camera transitions that do not reach the next stage
// (stage_camera_transition.hpp). A cancelled transition or a failed load
// leaves the player in the old stage, so the camera must be back at the pose
// it started from; before, it jumped to the destination's pose and stayed
// there. Waiting for the next stage to load must not count as a failed step.
#include "../Source/Core/stage_camera_transition.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
using namespace mtb::stage;
using mtb::survival::CameraPose;

static int failed(int check){std::fprintf(stderr,"stage camera transition cancel test failed at check %d\n",check);return check;}
static bool same(const CameraPose& a,const CameraPose& b){
 return a.x==b.x&&a.y==b.y&&a.z==b.z&&a.yaw==b.yaw&&a.pitch==b.pitch&&a.fov==b.fov;
}
// The same view: positions and angles within a hair, yaw the same direction.
static bool close(const CameraPose& a,const CameraPose& b){
 const auto near=[](double p,double q){return std::abs(p-q)<=1e-6*(1+std::abs(p)+std::abs(q));};
 return near(a.x,b.x)&&near(a.y,b.y)&&near(a.z,b.z)&&near(a.pitch,b.pitch)&&near(a.fov,b.fov)&&
        std::abs(std::remainder(a.yaw-b.yaw,360.0))<=1e-6;
}

struct Rng{std::uint64_t s;std::uint64_t next(){s^=s<<13;s^=s>>7;s^=s<<17;return s;}
 double unit(){return double(next()>>11)/9007199254740992.0;}};
static CameraPose random_pose(Rng& r){
 return {r.unit()*2000-1000,r.unit()*2000-1000,r.unit()*2000-1000,r.unit()*1440-720,r.unit()*170-85,30+r.unit()*90};
}

int main(){
 const CameraPose from{0,0,0,350,0,70},to{100,20,-30,20,15,90};
 // 1. Cancel half-way through the exit: back at the start, not at `to`.
 {
  StageCameraTransition flow;
  if(!flow.begin(1,{2,TransitionKind::Cinematic,1,true},from,to)||!flow.advance(.25)||!flow.advance(.25))return failed(1);
  const auto mid=flow.camera_pose();
  if(close(mid,from)||close(mid,to))return failed(2);
  if(!flow.cancel()||flow.busy()||flow.transition().state!=TransitionState::Failed)return failed(3);
  if(!same(flow.camera_pose(),from))return failed(4);
  // and it stays there; a new transition can start from it.
  if(flow.advance(.1)||!same(flow.camera_pose(),from))return failed(5);
  if(!flow.begin(1,{3,TransitionKind::Fade,.5,true},flow.camera_pose(),to))return failed(6);
 }
 // 2. A failed load after the whole exit: the camera had reached `to`; the
 //    player is still in the old stage, so it goes back to `from`.
 {
  StageCameraTransition flow;
  if(!flow.begin(1,{2,TransitionKind::Portal,.5,true},from,to))return failed(7);
  if(!flow.advance(.25)||!flow.advance(.25)||flow.transition().state!=TransitionState::Loading)return failed(8);
  if(!close(flow.camera_pose(),to))return failed(9);
  // 3. Frames while the next stage loads are accepted and change nothing.
  for(int i=0;i<30;++i)if(!flow.advance(1.0/60)||flow.transition().state!=TransitionState::Loading)return failed(10);
  if(!close(flow.camera_pose(),to))return failed(11);
  // A bad step is still refused while loading.
  if(flow.advance(-1)||flow.advance(std::nan(""))||flow.advance(1))return failed(12);
  if(!flow.complete_load(false)||flow.busy()||flow.transition().state!=TransitionState::Failed)return failed(13);
  if(!same(flow.camera_pose(),from))return failed(14);
 }
 // 4. The normal path is unchanged: load, enter, finish at `to`.
 {
  StageCameraTransition flow;
  if(!flow.begin(1,{2,TransitionKind::Fade,.5,true},from,to))return failed(15);
  if(!flow.advance(.25)||!flow.advance(.25)||!flow.advance(.1)||!flow.complete_load(true))return failed(16);
  if(!flow.advance(.25)||!flow.advance(.25)||!flow.finish()||flow.busy())return failed(17);
  if(flow.transition().state!=TransitionState::Complete||!close(flow.camera_pose(),to))return failed(18);
  // Cancel and load results are refused once finished.
  if(flow.cancel()||flow.complete_load(false)||!close(flow.camera_pose(),to))return failed(19);
 }
 // 5. A cancel while entering the new stage: the player never finished
 //    arriving, so the camera goes back to the start as well.
 {
  StageCameraTransition flow;
  if(!flow.begin(1,{2,TransitionKind::Fade,.25,true},from,to)||!flow.advance(.25)||!flow.complete_load(true)||!flow.advance(.1))return failed(20);
  if(!flow.cancel()||!same(flow.camera_pose(),from))return failed(21);
 }
 // 6. Seeded random use: every pose seen is a valid camera pose; a
 //    transition that ends without arriving leaves the camera at its `from`,
 //    one that finishes leaves it at its `to`; frames are never refused
 //    while a transition runs with a valid step.
 unsigned arrived=0,returned=0;
 for(unsigned seed=1;seed<=400;++seed){
  Rng r{0x9e3779b97f4a7c15ull*seed};
  StageCameraTransition flow;
  CameraPose a=random_pose(r),b=random_pose(r);
  for(unsigned op=0;op<300;++op){
   if(!flow.busy()){
    a=flow.transition().state==TransitionState::Idle?a:flow.camera_pose();
    b=random_pose(r);
    const double duration=.01+r.unit()*3;
    const auto kind=TransitionKind(r.next()%5);
    if(!flow.begin(1+r.next()%3,{4+r.next()%3,kind,duration,true},a,b))return failed(30);
    if(!same(flow.camera_pose(),a)&&!close(flow.camera_pose(),a))return failed(31);
    continue;
   }
   const auto state=flow.transition().state;
   const auto pick=r.next()%40;
   if(pick==0){
    if(!flow.cancel()){if(state!=TransitionState::Loading)return failed(32);}
    else{if(!same(flow.camera_pose(),a))return failed(33);++returned;}
   }else if(pick<3&&state==TransitionState::Loading){
    const bool ok=pick==1;
    if(!flow.complete_load(ok))return failed(34);
    if(!ok){if(flow.busy()||!same(flow.camera_pose(),a))return failed(35);++returned;}
   }else if(pick<5&&state==TransitionState::Entering){
    if(!flow.finish()||flow.busy()||!close(flow.camera_pose(),b))return failed(36);
    ++arrived;
   }else{
    if(!flow.advance(r.unit()*.25))return failed(37);
   }
   if(!mtb::survival::valid_camera_pose(flow.camera_pose()))return failed(38);
  }
 }
 if(!arrived||!returned)return failed(39);
 return 0;
}
