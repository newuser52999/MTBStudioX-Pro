#pragma once
#include "stage_physics_bridge.hpp"
#include "scene2d.hpp"
#include <array>
#include <cmath>

namespace mtb::fighting {

struct FighterBody {
    std::uint64_t object_id=0;
    scene2d::Bounds bounds{};
    double vx=0,vy=0;
    bool grounded=false;
};

// Physics provider adapter for active fighters and hit-reaction impulses.
// MatchRuntime remains authoritative for team/round/health; the host advances
// the selected PhysicsBridge once, then resolves both fighter bodies.
class FightingPhysicsRuntime {
    std::array<FighterBody,2> fighters_{};
    std::array<bool,2> registered_{{false,false}};
    // Best effort: puts a body back after a provider refused the second of two
    // changes. A provider that refuses this as well has failed already.
    static void restore(mtb::stage::PhysicsBridge& physics,const mtb::stage::PhysicsBodyState& b){
        (void)physics.set_character_position(b.object_id,b.x,b.y);
        (void)physics.set_character_velocity(b.object_id,b.vx,b.vy);
    }
public:
    const FighterBody* fighter(unsigned team) const {
        return team>=1&&team<=2&&registered_[team-1]?&fighters_[team-1]:nullptr;
    }
    bool attach(mtb::stage::PhysicsBridge& physics,unsigned team,
                std::uint64_t id,const scene2d::Bounds& bounds) {
        if(team<1||team>2||registered_[team-1]||!id||!bounds.valid()||
           bounds.width<=0||bounds.height<=0)return false;
        if(!physics.register_character({id,bounds.x,bounds.y,0,0}))return false;
        fighters_[team-1]={id,bounds,0,0,false};
        registered_[team-1]=true;return true;
    }
    bool detach(mtb::stage::PhysicsBridge& physics,unsigned team) {
        if(team<1||team>2||!registered_[team-1]||
           !physics.unregister_character(fighters_[team-1].object_id))return false;
        registered_[team-1]=false;fighters_[team-1]={};return true;
    }
    // Moves a fighter's body to where the host put it (walking is done by the
    // host), keeping its velocity, so the next world step starts from there.
    bool place(mtb::stage::PhysicsBridge& physics,unsigned team,const scene2d::Bounds& bounds) {
        if(team<1||team>2||!registered_[team-1]||!bounds.valid()||bounds.width<=0||bounds.height<=0)return false;
        auto& fighter=fighters_[team-1];
        // Read first, so a provider that takes the position but refuses the
        // velocity can be put back: on false the body and this record are
        // both as they were, instead of the body moved and the record not.
        mtb::stage::PhysicsBodyState before;
        if(!physics.read_character(fighter.object_id,before))return false;
        if(!physics.set_character_position(fighter.object_id,bounds.x,bounds.y))return false;
        if(!physics.set_character_velocity(fighter.object_id,fighter.vx,fighter.vy)){
            restore(physics,before);return false;
        }
        fighter.bounds=bounds;return true;
    }
    bool apply_hit_reaction(mtb::stage::PhysicsBridge& physics,unsigned team,
                            double impulse_x,double impulse_y) {
        if(team<1||team>2||!registered_[team-1]||
           !std::isfinite(impulse_x)||!std::isfinite(impulse_y)||
           std::abs(impulse_x)>10000||std::abs(impulse_y)>10000)return false;
        if(!physics.set_character_velocity(fighters_[team-1].object_id,impulse_x,impulse_y))return false;
        fighters_[team-1].vx=impulse_x;fighters_[team-1].vy=impulse_y;
        fighters_[team-1].grounded=false;return true;
    }
    // Apply a physical impulse J using inverse mass: delta-v = J * inverse_mass.
    // The existing apply_hit_reaction API remains a direct velocity override.
    bool apply_hit_impulse(mtb::stage::PhysicsBridge& physics,unsigned team,
                           double impulse_x,double impulse_y,double inverse_mass) {
        if(team<1||team>2||!registered_[team-1]||
           !std::isfinite(impulse_x)||!std::isfinite(impulse_y)||
           !std::isfinite(inverse_mass)||inverse_mass<0||
           std::abs(impulse_x)>10000||std::abs(impulse_y)>10000||inverse_mass>10000)
            return false;
        const auto& fighter=fighters_[team-1];
        const double vx=fighter.vx+impulse_x*inverse_mass;
        const double vy=fighter.vy+impulse_y*inverse_mass;
        if(!std::isfinite(vx)||!std::isfinite(vy)||std::abs(vx)>10000||std::abs(vy)>10000)
            return false;
        if(!physics.set_character_velocity(fighter.object_id,vx,vy))return false;
        auto& updated=fighters_[team-1];
        updated.vx=vx;updated.vy=vy;updated.grounded=false;
        return true;
    }
    bool resolve_after_world_step(mtb::stage::PhysicsBridge& physics,
                                  const mtb::stage::InteractiveStage& stage,
                                  unsigned team,double dt) {
        if(team<1||team>2||!registered_[team-1]||
           !std::isfinite(dt)||dt<0||dt>.25)return false;
        auto& fighter=fighters_[team-1];
        mtb::stage::PhysicsBodyState body;
        if(!physics.read_character(fighter.object_id,body))return false;
        mtb::stage::PhysicsBridge::CharacterResolution collision;
        if(!physics.resolve_character_motion(stage,fighter.object_id,fighter.bounds,
             {body.x,body.y,fighter.bounds.width,fighter.bounds.height},dt,collision))return false;
        double vx=body.vx,vy=body.vy;
        if(collision.hit_left||collision.hit_right)vx=0;
        if(collision.grounded||collision.hit_ceiling)vy=0;
        if(!physics.set_character_position(fighter.object_id,collision.bounds.x,collision.bounds.y))return false;
        if(!physics.set_character_velocity(fighter.object_id,vx,vy)){restore(physics,body);return false;}
        fighter.bounds=collision.bounds;fighter.vx=vx;fighter.vy=vy;
        fighter.grounded=collision.grounded;return true;
    }
};

} // namespace mtb::fighting
