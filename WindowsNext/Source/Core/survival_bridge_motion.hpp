#pragma once
// Survival Horror movement through the shared PhysicsBridge: the MTBX1 motion
// provider for SurvivalRuntime. The survival controls decide where the player
// wants to go; the bridge's basic provider moves the body and resolves it
// against the level's walls, the same path platformer play mode uses.
// Survival is top-down and the basic provider adds no gravity, so nothing
// falls. Walls arrive each step as plain bounds (a door can open between
// steps), so they are rebuilt as static stage objects every time.
#include "survival_physics_character.hpp"
#include "survival_motion_providers.hpp"
#include "stage_physics_basic.hpp"
#include "stage_objects.hpp"
#include <cmath>
#include <cstdint>
#include <vector>

namespace mtb::survival {

class BridgeMotion {
 mtb::stage::BasicPhysics basic_;
 mtb::stage::PhysicsBridge physics_;
 PhysicsCharacter character_;
 double width_=0,height_=0;
 bool ready_=false;
 static constexpr std::uint64_t body_id=1;
 bool start(const CharacterPose& pose,double width,double height){
  physics_.reset();
  character_=PhysicsCharacter{};
  character_.pose()=pose;
  ready_=false;
  if(!physics_.select(mtb::stage::PhysicsProvider::External,basic_.callbacks()))return false;
  if(!character_.attach(physics_,body_id,width,height))return false;
  width_=width;height_=height;ready_=true;return true;
 }
public:
 BridgeMotion()=default;
 // The bridge holds callbacks into basic_, so this object must not move.
 BridgeMotion(const BridgeMotion&)=delete;
 BridgeMotion& operator=(const BridgeMotion&)=delete;

 bool ready()const{return ready_;}
 // One step. `pose` is the host's current pose (it may have been teleported,
 // respawned or reset since the last step); it is updated only on success.
 bool solve(const ControlPolicy& controls,const CameraPolicy& camera,const ControlInput& input,
            double dt,CharacterPose& pose,double width,double height,
            const std::vector<mtb::scene2d::Bounds>& solids){
  if(!std::isfinite(dt)||dt<=0||dt>0.25)return false;
  if(!ready_||width!=width_||height!=height_){if(!start(pose,width,height))return false;}
  // Follow the host's pose, so a respawn or teleport is not undone.
  character_.pose()=pose;
  if(!physics_.set_character_position(body_id,pose.x,pose.y)){ready_=false;return false;}
  mtb::stage::InteractiveStage walls;
  std::uint64_t id=1;
  for(const auto& solid:solids){
   if(!solid.valid()||solid.width<=0||solid.height<=0)continue; // nothing to hit
   mtb::stage::InteractiveObject wall;
   wall.visual.id=id++;wall.visual.bounds=solid;wall.kind=mtb::stage::ObjectKind::Static;
   if(!walls.add(wall))return false;
  }
  if(!character_.prepare(physics_,controls,camera,input,dt))return false;
  if(!physics_.advance(dt)||!character_.resolve_after_world_step(physics_,walls,dt)){
   character_.cancel(physics_);return false;
  }
  pose=character_.pose();
  return true;
 }
 // Adds this object as the MTBX1 provider. It must outlive `providers`.
 bool install(MotionProviders& providers){
  return providers.add(PhysicsProvider::MTBX1,
   [this](const ControlPolicy& c,const CameraPolicy& cam,const ControlInput& in,double dt,
          CharacterPose& pose,double w,double h,const std::vector<mtb::scene2d::Bounds>& solids){
    return solve(c,cam,in,dt,pose,w,h,solids);
   });
 }
};

} // namespace mtb::survival
