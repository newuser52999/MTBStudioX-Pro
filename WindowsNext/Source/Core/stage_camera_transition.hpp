#pragma once
#include "stage_transition.hpp"
#include "survival_camera_transition.hpp"
namespace mtb::stage {
// Coordinates a cinematic camera move with the stage transition lifecycle.
// Camera state remains renderer-neutral and can be sampled by any camera backend.
class StageCameraTransition {
 StageTransitionSystem transition_;
 survival::CameraTransition camera_;
 survival::CameraPose held_pose_{};
 bool started_=false;
public:
 bool begin(uint64_t source,const StageTransitionRequest& request,
            const survival::CameraPose& from,const survival::CameraPose& to){
  if(started_||!survival::valid_camera_pose(from)||!survival::valid_camera_pose(to))return false;
  if(!transition_.begin(source,request))return false;
  if(!camera_.start(from,to,request.duration)){
   transition_.cancel();return false;
  }
  held_pose_=from;started_=true;return true;
 }
 bool advance(double seconds){
  if(!started_||!transition_.advance(seconds)||!camera_.advance(seconds))return false;
  held_pose_=camera_.pose();return true;
 }
 bool complete_load(bool success){if(!started_||!transition_.complete_load(success))return false;if(!success){held_pose_=camera_.pose();started_=false;}return true;}
 bool finish(){
  if(!started_||transition_.snapshot().state!=TransitionState::Entering)return false;
  camera_.finish();held_pose_=camera_.pose();
  if(!transition_.finish())return false;
  started_=false;return true;
 }
 bool cancel(){
  if(!started_||!transition_.cancel())return false;
  camera_.finish();held_pose_=camera_.pose();started_=false;return true;
 }
 bool busy()const{return transition_.busy();}
 const StageTransitionSnapshot& transition()const{return transition_.snapshot();}
 survival::CameraPose camera_pose()const{return started_?camera_.pose():held_pose_;}
};
}
