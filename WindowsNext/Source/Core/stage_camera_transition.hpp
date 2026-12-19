#pragma once
#include "stage_transition.hpp"
#include "survival_camera_transition.hpp"
#include <cmath>
namespace mtb::stage {
// Coordinates a cinematic camera move with the stage transition lifecycle.
// Camera state remains renderer-neutral and can be sampled by any camera backend.
// The camera moves from `from` to `to` while the old stage exits and holds
// still while the next stage loads and enters. A cancelled transition or a
// failed load leaves the player in the old stage, so the camera goes back to
// `from` (before, it jumped to the destination's pose and stayed there).
class StageCameraTransition {
 StageTransitionSystem transition_;
 survival::CameraTransition camera_;
 survival::CameraPose from_{},held_pose_{};
 bool started_=false;
public:
 bool begin(uint64_t source,const StageTransitionRequest& request,
            const survival::CameraPose& from,const survival::CameraPose& to){
  if(started_||!survival::valid_camera_pose(from)||!survival::valid_camera_pose(to))return false;
  if(!transition_.begin(source,request))return false;
  if(!camera_.start(from,to,request.duration)){
   transition_.cancel();return false;
  }
  from_=from;held_pose_=from;started_=true;return true;
 }
 // While the next stage loads there is nothing to move: a valid step is
 // accepted and changes nothing (before, every frame of loading was refused).
 bool advance(double seconds){
  if(!started_)return false;
  if(transition_.snapshot().state==TransitionState::Loading)
   return std::isfinite(seconds)&&seconds>=0&&seconds<=.25;
  if(!transition_.advance(seconds)||!camera_.advance(seconds))return false;
  held_pose_=camera_.pose();return true;
 }
 bool complete_load(bool success){
  if(!started_||!transition_.complete_load(success))return false;
  if(!success){camera_.finish();held_pose_=from_;started_=false;}
  return true;
 }
 bool finish(){
  if(!started_||transition_.snapshot().state!=TransitionState::Entering)return false;
  camera_.finish();held_pose_=camera_.pose();
  if(!transition_.finish())return false;
  started_=false;return true;
 }
 bool cancel(){
  if(!started_||!transition_.cancel())return false;
  camera_.finish();held_pose_=from_;started_=false;return true;
 }
 bool busy()const{return transition_.busy();}
 const StageTransitionSnapshot& transition()const{return transition_.snapshot();}
 survival::CameraPose camera_pose()const{return started_?camera_.pose():held_pose_;}
};
}
