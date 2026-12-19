#pragma once
#include "stage_checkpoint.hpp"
#include "stage_finishers.hpp"
#include "frame_countdown.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
namespace mtb::stage {
enum class TransitionKind {Cut,Fade,FadeThroughBlack,Portal,Cinematic};
enum class TransitionState {Idle,Exiting,Loading,Entering,Complete,Failed};
struct StageTransitionRequest {std::uint64_t target_stage=0;TransitionKind kind=TransitionKind::Fade;double duration=.5;bool preserve_checkpoint=true;};
struct StageTransitionSnapshot {std::uint64_t source_stage=0,target_stage=0;TransitionKind kind=TransitionKind::Fade;TransitionState state=TransitionState::Idle;double elapsed=0,duration=.5,progress=0;};
class StageTransitionSystem {
 StageTransitionSnapshot current_{};bool busy_=false;
public:
 bool begin(std::uint64_t source,const StageTransitionRequest& request){
 if(busy_||!source||!request.target_stage||source==request.target_stage||static_cast<unsigned>(request.kind)>static_cast<unsigned>(TransitionKind::Cinematic)||!std::isfinite(request.duration)||request.duration<=0||request.duration>30)return false;
 current_={source,request.target_stage,request.kind,TransitionState::Exiting,0,request.duration,0};busy_=true;return true;
 }
 bool advance(double dt){
 if(!busy_||(current_.state!=TransitionState::Exiting&&current_.state!=TransitionState::Entering)||!std::isfinite(dt)||dt<0||dt>.25)return false;
 // Within a microsecond of the end is the end: adding dt each frame leaves
 // rounding residue, which held a 0.5 s fade at 30 Hz for 16 frames, not 15.
 const double elapsed=current_.elapsed+dt;
 current_.elapsed=mtb::gameplay::reached(elapsed,current_.duration)?current_.duration:elapsed;
 current_.progress=current_.elapsed/current_.duration;
 if(current_.progress>=1&&current_.state==TransitionState::Exiting)current_.state=TransitionState::Loading;return true;
 }
 bool complete_load(bool success){
 if(!busy_||current_.state!=TransitionState::Loading)return false;
 if(!success){current_.state=TransitionState::Failed;busy_=false;return true;}
 current_.state=TransitionState::Entering;current_.elapsed=0;current_.progress=0;return true;
 }
 bool finish(){
 if(!busy_||current_.state!=TransitionState::Entering)return false;
 current_.state=TransitionState::Complete;current_.progress=1;busy_=false;return true;
 }
 bool cancel(){if(!busy_||current_.state==TransitionState::Loading)return false;current_.state=TransitionState::Failed;busy_=false;return true;}
 bool busy()const{return busy_;}
 const StageTransitionSnapshot& snapshot()const{return current_;}
};
}
