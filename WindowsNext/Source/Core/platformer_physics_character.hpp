#pragma once
#include "platformer_motion.hpp"
#include "stage_physics_bridge.hpp"

namespace mtb::platformer {

// Uses the currently selected PhysicsBridge provider (MTBX, PhysX, or another
// adapter). The host advances the shared physics world once per frame.
class PhysicsCharacter {
    Motion motion_{};
    std::uint64_t body_id_=0;
    double width_=1,height_=1;
    double previous_x_=0,previous_y_=0;
    bool registered_=false,prepared_=false;
public:
    Motion& motion(){return motion_;}
    const Motion& motion()const{return motion_;}
    bool attach(mtb::stage::PhysicsBridge& physics,std::uint64_t id,
                double width,double height) {
        if(registered_||!id||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0)return false;
        if(!physics.register_character({id,motion_.x,motion_.y,motion_.vx,motion_.vy}))return false;
        body_id_=id;width_=width;height_=height;registered_=true;prepared_=false;return true;
    }
    bool detach(mtb::stage::PhysicsBridge& physics) {
        if(!registered_||!physics.unregister_character(body_id_))return false;
        registered_=false;prepared_=false;body_id_=0;return true;
    }
    bool prepare(mtb::stage::PhysicsBridge& physics,const Tuning& tuning,Input input,double dt) {
        if(!registered_||prepared_||!std::isfinite(dt)||dt<=0||dt>0.1)return false;
        const double start_x=motion_.x;
        const double start_y=motion_.y;
        Motion candidate=motion_;
        step(candidate,tuning,input,dt);
        // The provider is authoritative for position. Keep the candidate's
        // timers/velocity locally, but do not publish them until the provider
        // accepts the velocity update.
        candidate.x=start_x;
        candidate.y=start_y;
        if(!physics.set_character_velocity(body_id_,candidate.vx,candidate.vy))
            return false;
        previous_x_=start_x;
        previous_y_=start_y;
        motion_=candidate;
        prepared_=true;
        return true;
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
        motion_.x=collision.bounds.x;motion_.y=collision.bounds.y;
        motion_.vx=vx;motion_.vy=vy;motion_.grounded=collision.grounded;
        prepared_=false;return true;
    }
};

} // namespace mtb::platformer
