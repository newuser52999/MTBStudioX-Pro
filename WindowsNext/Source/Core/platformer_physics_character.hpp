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
    std::uint64_t support_platform_=0;
    bool registered_=false,prepared_=false;
public:
    Motion& motion(){return motion_;}
    const Motion& motion()const{return motion_;}
    std::uint64_t body_id()const{return body_id_;}
    scene2d::Bounds bounds()const{return {motion_.x,motion_.y,width_,height_};}
    // Commit a collision-checked kinematic pose between world steps.
    bool place_kinematic(stage::PhysicsBridge& physics,double x,double y,bool grounded) {
        if(!registered_||prepared_||!scene2d::Bounds{x,y,width_,height_}.valid())return false;
        stage::PhysicsBodyState before;
        if(!physics.read_character(body_id_,before)||
           !physics.set_character_velocity(body_id_,0,0))return false;
        if(!physics.set_character_position(body_id_,x,y)){
            physics.set_character_velocity(body_id_,before.vx,before.vy);
            return false;
        }
        motion_.x=x;motion_.y=y;motion_.vx=0;motion_.vy=0;
        motion_.grounded=grounded;motion_.dash_left=0;
        motion_.jump_buffer_left=0;motion_.coyote_left=0;
        support_platform_=0;
        return true;
    }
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
        // Step a copy so a rejected frame leaves jump buffer, coyote time,
        // dash and grounded state untouched (before, a failed velocity write
        // consumed the jump and could leave NaN velocity behind).
        Motion next=motion_;
        step(next,tuning,input,dt);
        if(!std::isfinite(next.vx)||!std::isfinite(next.vy)||
           !physics.set_character_velocity(body_id_,next.vx,next.vy))return false;
        previous_x_=motion_.x;previous_y_=motion_.y;
        next.x=previous_x_;next.y=previous_y_;
        motion_=next;prepared_=true;return true;
    }
    bool prepared()const{return prepared_;}
    // Ends a prepared frame whose world step or resolve failed, so the next
    // prepare can run. The provider body goes back to the last resolved
    // position. Returns false if nothing was prepared or the provider refused
    // the position; the frame is ended either way.
    bool cancel(mtb::stage::PhysicsBridge& physics) {
        if(!registered_||!prepared_)return false;
        prepared_=false;
        return physics.set_character_position(body_id_,previous_x_,previous_y_);
    }
    // The platform the character is standing on after the last resolve, or 0.
    std::uint64_t support_platform()const{return support_platform_;}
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
        support_platform_=collision.support_platform;
        prepared_=false;return true;
    }
};

} // namespace mtb::platformer
