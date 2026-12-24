// Stage transitions, transition camera moves and stage effects end on the
// frame their length says, at any frame rate. Before, each added dt per frame
// and compared with the length, and the rounding residue kept 74 of 204
// length and rate pairs running one frame over: a 0.5 s fade at 30 Hz took
// 16 frames, not 15, and the camera stopped a hair short of its target pose
// on the frame the old stage finished exiting.
#include "../Source/Core/stage_camera_transition.hpp"
#include "../Source/Core/stage_effects.hpp"
#include "../Source/Core/stage_transition.hpp"
#include "../Source/Core/survival_camera_transition.hpp"
#include <cmath>
#include <cstdio>
#include <random>

namespace {
int failures=0;
void check(bool ok,int id,const char* what,double rate=0,double length=0,int got=0,int want=0){
 if(ok)return;
 ++failures;
 std::fprintf(stderr,"stage_transition_timing_test check %d failed: %s (rate %g Hz, length %g s, frames %d, expected %d)\n",
  id,what,rate,length,got,want);
}
// Frames a length lasts at a rate: ceil(length*rate), with a whole number of
// frames exactly (30 * 0.5 = 15, not 15.0000001).
int frames_for(double length,double rate){return static_cast<int>(std::ceil(length*rate-1e-7));}

const double rates[]={30,48,50,59.94,60,72,75,90,100,120,144,165,240};
const double lengths[]={0.1,0.2,0.25,0.3,0.4,0.5,0.6,0.7,0.75,0.8,0.9,1.0,1.1,1.5,2.0,2.5,3.0,8.0};
}

int main(){
 using namespace mtb;
 const survival::CameraPose from{0,0,0,170,0,70},to{10,-20,30,-170,15,90};

 for(double rate:rates)for(double length:lengths){
  const double dt=1.0/rate;
  const int want=frames_for(length,rate);

  // 1. The old stage exits for exactly its length, then loads; the new one
  // enters for the same length and reports progress 1 on its last frame.
  stage::StageTransitionSystem transition;
  if(!transition.begin(1,{2,stage::TransitionKind::Fade,length,true})){check(false,1,"begin refused",rate,length);continue;}
  int exiting=0;
  while(transition.snapshot().state==stage::TransitionState::Exiting&&exiting<100000){
   if(!transition.advance(dt))break;
   ++exiting;
  }
  check(exiting==want,2,"exit length",rate,length,exiting,want);
  check(transition.snapshot().state==stage::TransitionState::Loading&&transition.snapshot().progress==1.0,3,
   "exit ends at progress 1",rate,length);
  if(!transition.complete_load(true)){check(false,4,"load refused",rate,length);continue;}
  int entering=0;
  while(transition.snapshot().progress<1.0&&entering<100000){
   if(!transition.advance(dt))break;
   ++entering;
  }
  check(entering==want,5,"enter length",rate,length,entering,want);
  check(transition.finish()&&transition.snapshot().state==stage::TransitionState::Complete,6,"finish",rate,length);

  // 2. The camera move lasts its length and lands exactly on the target.
  survival::CameraTransition camera;
  if(!camera.start(from,to,length)){check(false,7,"camera start refused",rate,length);continue;}
  int moving=0;
  while(camera.playing()&&moving<100000){camera.advance(dt);++moving;}
  check(moving==want,8,"camera length",rate,length,moving,want);
  const auto end=camera.pose();
  check(camera.progress()==1.0&&end.x==to.x&&end.y==to.y&&end.z==to.z&&end.fov==to.fov,9,"camera ends on target",rate,length);

  // 3. Together: on the frame the old stage finishes exiting, the camera
  // already rests on the target pose (before, it was a hair short and only
  // snapped there at finish()).
  stage::StageCameraTransition flow;
  if(!flow.begin(1,{2,stage::TransitionKind::Cinematic,length,true},from,to)){check(false,10,"flow begin refused",rate,length);continue;}
  int frames=0;
  while(flow.transition().state==stage::TransitionState::Exiting&&frames<100000){
   if(!flow.advance(dt))break;
   ++frames;
  }
  const auto held=flow.camera_pose();
  check(frames==want&&held.x==to.x&&held.y==to.y&&held.z==to.z&&held.pitch==to.pitch&&held.fov==to.fov,11,
   "camera on target when loading starts",rate,length,frames,want);

  // 4. Stage effects (debris from a broken crate) live exactly their length.
  stage::StageEffects effects;
  if(!effects.spawn(stage::EffectKind::Debris,1,0,0,0,0,length)){check(false,12,"spawn refused",rate,length);continue;}
  int alive=0;
  while(!effects.all().empty()&&alive<100000){effects.advance(dt,0);++alive;}
  check(alive==want,13,"effect life",rate,length,alive,want);
 }

 // 5. Uneven frame times. Each frame is a whole number of 1/7200 s ticks, so
 // the frame that reaches the length is known exactly by integer counting.
 std::mt19937 rng(20261219);
 std::uniform_int_distribution<int> tick(1,1800),length_ticks(72,7200*4);
 for(int run=0;run<2000;++run){
  const int target=length_ticks(rng);
  const double length=target/7200.0;
  stage::StageTransitionSystem transition;
  survival::CameraTransition camera;
  if(!transition.begin(1,{2,stage::TransitionKind::Portal,length,true})||!camera.start(from,to,length)){
   check(false,14,"uneven begin refused",0,length);continue;
  }
  int ticks=0,frames=0,want=-1,got_transition=-1,got_camera=-1;
  while((got_transition<0||got_camera<0)&&frames<10000){
   const int step=tick(rng);
   ticks+=step;++frames;
   if(want<0&&ticks>=target)want=frames;
   if(got_transition<0){
    transition.advance(step/7200.0);
    if(transition.snapshot().state==stage::TransitionState::Loading)got_transition=frames;
   }
   if(got_camera<0){camera.advance(step/7200.0);if(!camera.playing())got_camera=frames;}
  }
  check(got_transition==want,15,"uneven exit length",0,length,got_transition,want);
  check(got_camera==want,16,"uneven camera length",0,length,got_camera,want);
 }

 // 6. Bad frame times are refused and change nothing.
 {
  stage::StageTransitionSystem transition;
  transition.begin(1,{2,stage::TransitionKind::Fade,0.5,true});
  transition.advance(0.1);
  const double before=transition.snapshot().elapsed;
  const bool refused=!transition.advance(NAN)&&!transition.advance(-0.01)&&!transition.advance(0.3)&&
   !transition.advance(INFINITY);
  check(refused&&transition.snapshot().elapsed==before&&transition.snapshot().state==stage::TransitionState::Exiting,17,
   "bad dt refused untouched");
  survival::CameraTransition camera;
  camera.start(from,to,0.5);
  camera.advance(0.1);
  const double progress=camera.progress();
  check(!camera.advance(NAN)&&!camera.advance(-1)&&camera.progress()==progress&&camera.playing(),18,
   "camera bad dt refused untouched");
  // A zero-length camera move is already there.
  survival::CameraTransition instant;
  check(instant.start(from,to,0)&&!instant.playing()&&instant.pose().x==to.x,19,"zero-length camera move");
 }

 if(failures){std::fprintf(stderr,"stage_transition_timing_test: %d failures\n",failures);return 1;}
 std::puts("stage_transition_timing_test passed");
 return 0;
}
