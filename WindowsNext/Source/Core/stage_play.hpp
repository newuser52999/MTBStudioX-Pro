#pragma once
#include "platformer_physics_character.hpp"
#include "stage_character_health.hpp"
#include "stage_checkpoint.hpp"
#include "stage_effects.hpp"
#include "stage_physics_basic.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mtb::stage {

struct PlayInput { double move=0; bool jump=false, attack=false; }; // held state

// A small playable level built from the stage modules. Renderer independent.
// World units are pixels of a 640x360 view; y points down.
class StagePlay {
public:
    static constexpr double world_width=1280, world_height=360;
    static constexpr double player_width=24, player_height=48;
    static constexpr double spawn_x=40, spawn_y=272;
    static constexpr std::uint64_t player_id=1, key_id=30, door_id=40, crate_id=50,
                                   checkpoint_id=60, goal_id=70;

    StagePlay()=default;
    StagePlay(const StagePlay&)=delete;
    StagePlay& operator=(const StagePlay&)=delete;

    bool reset() {
        physics_.reset();
        stage_=InteractiveStage{};
        checkpoints_=StageCheckpointSystem{};
        effects_.clear();
        character_=platformer::PhysicsCharacter{};
        health_.configure(100,.75);
        accumulator_=0; coins_=0; deaths_=0;
        has_key_=won_=jump_held_=attack_held_=jump_pending_=attack_pending_=false;
        facing_=1;
        if(!physics_.select(PhysicsProvider::External,basic_.callbacks()))return false;

        bool ok=add(10,ObjectKind::Static,-20,-200,20,600)      // left wall
             && add(11,ObjectKind::Static,world_width,-200,20,600)
             && add(12,ObjectKind::Static,0,320,420,40)          // ground, then a pit
             && add(13,ObjectKind::Static,500,320,780,40)
             && add(20,ObjectKind::Platform,160,250,100,12)
             && add(21,ObjectKind::Platform,300,190,90,12)
             && add(key_id,ObjectKind::Pickup,335,164,18,18)
             && add(31,ObjectKind::Pickup,200,226,14,14)         // coins
             && add(32,ObjectKind::Pickup,452,250,14,14)
             && add(33,ObjectKind::Pickup,1040,290,14,14)
             && add(35,ObjectKind::Hazard,640,304,60,16)
             && stage_.configure_hazard(35,25,0,0)
             && add(door_id,ObjectKind::Door,820,100,20,220)
             && stage_.configure_door(door_id,true,key_id)
             && add(crate_id,ObjectKind::Destructible,940,272,40,48)
             && checkpoints_.add(checkpoint_id,540,spawn_y)
             && checkpoints_.add(1,spawn_x,spawn_y)
             && checkpoints_.activate(1);
        if(!ok)return false;
        character_.motion().x=spawn_x;
        character_.motion().y=spawn_y;
        return character_.attach(physics_,player_id,player_width,player_height);
    }

    // Advances in fixed 60 Hz steps. Long pauses are capped, not replayed.
    bool update(double seconds,const PlayInput& input) {
        if(!std::isfinite(seconds)||seconds<0)return false;
        if(input.jump&&!jump_held_)jump_pending_=true;
        if(input.attack&&!attack_held_)attack_pending_=true;
        jump_held_=input.jump; attack_held_=input.attack;
        accumulator_+=(std::min)(seconds,.1);
        const double dt=1.0/60.0;
        while(accumulator_>=dt) {
            accumulator_-=dt;
            if(!step(dt,input.move))return false;
        }
        return true;
    }

    const InteractiveStage& stage()const{return stage_;}
    const StageEffects& effects()const{return effects_;}
    const CharacterHealth& health()const{return health_;}
    const platformer::Motion& player()const{return character_.motion();}
    std::uint64_t checkpoint()const{return checkpoints_.active_id();}
    unsigned coins()const{return coins_;}
    unsigned deaths()const{return deaths_;}
    bool has_key()const{return has_key_;}
    bool won()const{return won_;}
    int facing()const{return facing_;}

private:
    static platformer::Tuning tuning() {
        platformer::Tuning t;
        t.run_speed=200; t.acceleration=1800; t.gravity=1000; t.jump_speed=420;
        t.max_fall_speed=600; t.dash_speed=450;
        return t;
    }
    bool add(std::uint64_t id,ObjectKind kind,double x,double y,double w,double h) {
        InteractiveObject o;
        o.visual.id=id; o.visual.bounds={x,y,w,h}; o.kind=kind;
        if(kind==ObjectKind::Destructible)o.health=50;
        return stage_.add(o);
    }
    scene2d::Bounds bounds()const {
        return {character_.motion().x,character_.motion().y,player_width,player_height};
    }
    bool respawn() {
        CheckpointState point;
        if(!checkpoints_.active(point)||!checkpoints_.respawn(physics_,health_,player_id))return false;
        character_.motion()=platformer::Motion{};
        character_.motion().x=point.x;
        character_.motion().y=point.y;
        ++deaths_;
        return true;
    }
    bool step(double dt,double move) {
        if(won_)return effects_.advance(dt);
        if(!std::isfinite(move))move=0;
        move=std::clamp(move,-1.0,1.0);
        if(move>0.1)facing_=1;
        if(move<-0.1)facing_=-1;

        platformer::Input input;
        input.move=move; input.jump_pressed=jump_pending_;
        jump_pending_=false;
        if(!character_.prepare(physics_,tuning(),input,dt)||!physics_.advance(dt)||
           !character_.resolve_after_world_step(physics_,stage_,dt))return false;

        if(!stage_.advance_doors(dt)||!stage_.advance_hazards(dt)||
           !health_.advance(dt)||!effects_.advance(dt))return false;
        interact();
        if(attack_pending_){attack_pending_=false;attack();}

        PhysicsBridge::CharacterContact contact;
        if(!physics_.query_character_contacts(stage_,player_id,bounds(),dt,contact))return false;
        if(contact.hazard_damage>0&&!health_.apply_damage(25))return false;
        if(!health_.alive()||character_.motion().y>world_height+40)return respawn();
        return true;
    }
    void interact() {
        const auto body=bounds();
        for(auto id:stage_.query(body,ObjectKind::Pickup)) {
            if(id==key_id)has_key_=true; else ++coins_;
            stage_.set_enabled(id,false);
        }
        CheckpointState middle;
        for(const auto& point:checkpoints_.snapshot())
            if(point.id==checkpoint_id&&body.intersects({point.x,point.y,player_width,player_height}))
                checkpoints_.activate(point.id);
        const auto* door=stage_.find(door_id);
        if(has_key_&&door&&door->locked) {
            const auto& d=door->visual.bounds;
            if(body.intersects({d.x-8,d.y,d.width+16,d.height})) {
                stage_.unlock_door(door_id,key_id);
                stage_.set_door_open(door_id,true);
            }
        }
        if(body.x>=1200)won_=true;
    }
    void attack() {
        const auto body=bounds();
        const scene2d::Bounds reach{facing_>0?body.x+body.width:body.x-20,body.y,20,body.height};
        for(auto id:stage_.query(reach,ObjectKind::Destructible))
            effects_.damage_and_emit(stage_,id,25);
    }

    BasicPhysics basic_;
    PhysicsBridge physics_;
    InteractiveStage stage_;
    StageCheckpointSystem checkpoints_;
    CharacterHealth health_;
    StageEffects effects_;
    platformer::PhysicsCharacter character_;
    double accumulator_=0;
    unsigned coins_=0,deaths_=0;
    int facing_=1;
    bool has_key_=false,won_=false,jump_held_=false,attack_held_=false,
         jump_pending_=false,attack_pending_=false;
};

} // namespace mtb::stage
