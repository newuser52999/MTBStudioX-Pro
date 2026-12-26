#pragma once
#include "survival_character_motion.hpp"
#include "stage_physics_bridge.hpp"
#include "scene2d.hpp"
#include <cmath>
#include <cstdint>

namespace mtb::survival {

// Provider-backed survival character adapter. Call prepare before the host's
// single shared PhysicsBridge::advance(), then resolve_after_world_step.
class PhysicsCharacter {
    CharacterPose pose_{};
    CharacterPose previous_pose_{};
    double previous_vx_=0,previous_vy_=0;
    std::uint64_t body_id_=0;
    double width_=1,height_=1;
    double previous_x_=0,previous_y_=0;
    bool registered_=false,prepared_=false;
public:
    CharacterPose& pose(){return pose_;}
    const CharacterPose& pose()const{return pose_;}
    bool attach(mtb::stage::PhysicsBridge& physics,std::uint64_t id,
                double width,double height) {
        if(registered_||!id||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)return false;
        if(!mtb::scene2d::Bounds{pose_.x,pose_.y,width,height}.valid())return false;
        if(!physics.register_character({id,pose_.x,pose_.y,0,0}))return false;
        body_id_=id;width_=width;height_=height;registered_=true;prepared_=false;return true;
    }
    bool detach(mtb::stage::PhysicsBridge& physics) {
        if(!registered_||!physics.unregister_character(body_id_))return false;
        registered_=false;prepared_=false;body_id_=0;return true;
    }
    bool prepare(mtb::stage::PhysicsBridge& physics,const ControlPolicy& controls,
                 const CameraPolicy& camera,const ControlInput& input,double dt) {
        if(!registered_||prepared_||!std::isfinite(dt)||dt<=0||dt>0.25)return false;
        if(!mtb::scene2d::Bounds{pose_.x,pose_.y,width_,height_}.valid())return false;
        mtb::stage::PhysicsBodyState before;
        if(!physics.read_character(body_id_,before))return false;
        previous_pose_=pose_;
        previous_vx_=before.vx;previous_vy_=before.vy;
        previous_x_=pose_.x;previous_y_=pose_.y;
        CharacterPose predicted=pose_;
        if(!advance_character(controls,camera,input,dt,predicted))return false;
        if(!mtb::scene2d::Bounds{predicted.x,predicted.y,width_,height_}.valid())return false;
        const double vx=(predicted.x-pose_.x)/dt;
        const double vy=(predicted.y-pose_.y)/dt;
        if(!std::isfinite(vx)||!std::isfinite(vy)||!physics.set_character_velocity(body_id_,vx,vy))return false;
        pose_.heading=predicted.heading;
        pose_.camera_yaw=predicted.camera_yaw;
        pose_.camera_pitch=predicted.camera_pitch;
        prepared_=true;return true;
    }
    bool prepared()const{return prepared_;}
    // Ends a prepared frame whose world step or resolve failed, so the next
    // prepare can run; the provider body returns to the last resolved pose.
    bool cancel(mtb::stage::PhysicsBridge& physics) {
        if(!registered_||!prepared_)return false;
        prepared_=false;
        const bool position_ok=physics.set_character_position(body_id_,previous_pose_.x,previous_pose_.y);
        const bool velocity_ok=physics.set_character_velocity(body_id_,previous_vx_,previous_vy_);
        pose_=previous_pose_;
        return position_ok&&velocity_ok;
    }
    bool resolve_after_world_step(mtb::stage::PhysicsBridge& physics,
                                  const mtb::stage::InteractiveStage& stage,double dt) {
        if(!registered_||!prepared_||!std::isfinite(dt)||dt<0||dt>0.25)return false;
        mtb::stage::PhysicsBodyState body;
        if(!physics.read_character(body_id_,body))return false;
        mtb::stage::PhysicsBridge::CharacterResolution collision;
        if(!physics.resolve_character_motion(stage,body_id_,
              {previous_x_,previous_y_,width_,height_},
              {body.x,body.y,width_,height_},dt,collision))return false;
        double vx=body.vx,vy=body.vy;
        if(collision.hit_left||collision.hit_right)vx=0;
        if(collision.grounded||collision.hit_ceiling)vy=0;
        if(!physics.set_character_position(body_id_,collision.bounds.x,collision.bounds.y)||
           !physics.set_character_velocity(body_id_,vx,vy))return false;
        pose_.x=collision.bounds.x;pose_.y=collision.bounds.y;
        prepared_=false;return true;
    }
};

} // namespace mtb::survival
