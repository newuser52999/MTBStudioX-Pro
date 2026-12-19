#pragma once
#include "platformer_abilities.hpp"
#include "platformer_physics_character.hpp"
#include "stage_character_health.hpp"
#include "stage_checkpoint.hpp"
#include "stage_effects.hpp"
#include "frame_countdown.hpp"
#include "stage_physics_basic.hpp"
#include "stage_transition.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace mtb::stage {

struct PlayInput { double move=0; bool jump=false, attack=false, shield=false, heal=false; }; // held state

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

    // The built-in test level.
    bool reset() {
        if(!begin())return false;
        loaded_=false;loaded_objects_=InteractiveStage{};loaded_points_=StageCheckpointSystem{};
        world_w_=world_width; world_h_=world_height; goal_x_=1200;
        stage_=InteractiveStage{};
        checkpoints_=StageCheckpointSystem{};
        effects_.clear();
        const bool ok=add(10,ObjectKind::Static,-20,-200,20,600)      // left wall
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
        return ok&&place(spawn_x,spawn_y);
    }

    // Plays a stage built in the editor: its objects and checkpoints, as saved in
    // the project. The player starts at the active checkpoint, or the first one,
    // or on the leftmost ground with room. A stage from the editor has no
    // goal line, so it is played rather than won.
    bool load(const InteractiveStage& objects,const StageCheckpointSystem& checkpoints) {
        if(!begin())return false;
        loaded_objects_=objects;loaded_points_=checkpoints;loaded_=true;
        stage_=objects;
        checkpoints_=checkpoints;
        goal_x_=0;
        double right=0,bottom=0;
        bool any=false;
        for(const auto& object:stage_.objects()) {
            if(!object.enabled)continue;
            any=true;
            right=(std::max)(right,object.visual.bounds.x+object.visual.bounds.width);
            bottom=(std::max)(bottom,object.visual.bounds.y+object.visual.bounds.height);
            // A lift's whole path is part of the stage: riding one below the
            // lowest ground is not falling out of it.
            if(moves(object)) {
                right=(std::max)(right,(std::max)(object.start_x,object.end_x)+object.visual.bounds.width);
                bottom=(std::max)(bottom,(std::max)(object.start_y,object.end_y)+object.visual.bounds.height);
            }
        }
        if(!any)return false; // nothing to stand on
        world_w_=(std::max)(world_width,right);
        world_h_=(std::max)(world_height,bottom);
        CheckpointState point;
        if(checkpoints_.active(point))return place_at(point)&&board_lift();
        const auto points=checkpoints_.snapshot();
        if(!points.empty()&&checkpoints_.activate(points.front().id))
            return place_at(points.front())&&board_lift();
        if(!find_start(point))return false;
        return checkpoints_.add(1,point.x,point.y)&&checkpoints_.activate(1)&&place_at(point)&&board_lift();
    }

    // Advances in fixed 60 Hz steps. Long pauses are capped, not replayed.
    // A step is due once the time owed is within a microsecond of one: real
    // frame times are whole clock ticks, so a 60 Hz display hands over
    // 0.016666667 or 0.016666666 s, and a strict >= skipped a step one frame
    // and ran two the next, a third of the time.
    bool update(double seconds,const PlayInput& input) {
        if(!std::isfinite(seconds)||seconds<0)return false;
        if(input.jump&&!jump_held_)jump_pending_=true;
        if(input.attack&&!attack_held_)attack_pending_=true;
        if(input.shield&&!shield_held_)shield_pending_=true;
        if(input.heal&&!heal_held_)heal_pending_=true;
        jump_held_=input.jump; attack_held_=input.attack;
        shield_held_=input.shield; heal_held_=input.heal;
        accumulator_+=(std::min)(seconds,.1);
        const double dt=1.0/60.0;
        while(mtb::gameplay::reached(accumulator_,dt)) {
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
    // The moving platform carrying the player, or 0.
    std::uint64_t carrier()const{return carrier_;}
    double world_w()const{return world_w_;}
    double goal_x()const{return goal_x_;}
    std::vector<CheckpointState> checkpoints()const{return checkpoints_.snapshot();}
    // Plays the same stage again, test level or loaded stage alike.
    bool restart(){return loaded_?load(loaded_objects_,loaded_points_):reset();}
    // After a failed update: starts the same stage again, and only falls back to
    // the test level when that stage can no longer be built.
    bool recover(){return restart()||reset();}
    double world_h()const{return world_h_;}
    unsigned coins()const{return coins_;}
    // The platformer's ability system: mana, a shield that stops hazard damage
    // and a heal, each with its own cooldown.
    double mana()const{return ability_.mana;}
    double shield_remaining()const{return ability_.shield_seconds;}
    double cooldown(platformer::AbilityKind kind)const{return ability_.cooldowns[static_cast<unsigned>(kind)];}
    // How dark the screen should be: 0 normally, rising to 1 as the stage fades
    // out for a respawn and falling back as it fades in.
    double fade()const{
        if(!transition_.busy())return 0;
        const auto& now=transition_.snapshot();
        if(now.state==TransitionState::Exiting)return now.progress;
        if(now.state==TransitionState::Loading)return 1;
        if(now.state==TransitionState::Entering)return 1-now.progress;
        return 0;
    }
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
    bool begin() {
        physics_.reset();
        stage_=InteractiveStage{};
        checkpoints_=StageCheckpointSystem{};
        effects_.clear();
        character_=platformer::PhysicsCharacter{};
        health_.configure(100,hit_pause);
        accumulator_=0; coins_=0; deaths_=0; carrier_=0;
        keys_.clear();
        has_key_=won_=jump_held_=attack_held_=jump_pending_=attack_pending_=false;
        shield_held_=heal_held_=shield_pending_=heal_pending_=false;
        ability_=platformer::AbilityState{};
        transition_=StageTransitionSystem{};
        facing_=1;
        return physics_.select(PhysicsProvider::External,basic_.callbacks());
    }
    bool place(double x,double y) {
        character_.motion().x=x;
        character_.motion().y=y;
        return character_.attach(physics_,player_id,player_width,player_height);
    }
    bool place_at(const CheckpointState& point) {
        double x=point.x,y=point.y;
        settle(x,y);
        return place(x,y);
    }
    static bool moves(const InteractiveObject& o){return o.kind==ObjectKind::Platform&&o.speed>0;}
    bool blocks(const InteractiveObject& o)const {
        if(!o.enabled||!o.visual.collidable)return false;
        if(o.kind==ObjectKind::Door)return !stage_.door_passable(o.visual.id);
        return o.kind==ObjectKind::Static||o.kind==ObjectKind::Destructible;
    }
    // Room for the player at this spot, and no hazard.
    bool free_spot(double x,double y)const {
        const scene2d::Bounds box{x,y,player_width,player_height};
        for(const auto& o:stage_.objects())
            if(o.visual.bounds.intersects(box)&&
               (blocks(o)||(o.enabled&&o.visual.collidable&&o.kind==ObjectKind::Hazard)))return false;
        return true;
    }
    // A start point sunk into ground, or with its feet inside a platform, stands
    // on top of it. Collision only stops a body that comes from outside, so
    // without this the player drops through, dies and comes back to the same
    // spot for ever. Left alone when something solid is in the way above.
    void settle(double x,double& y)const {
        const scene2d::Bounds from{x,y,player_width,player_height};
        const double feet=y+player_height;
        auto to=from;
        for(const auto& o:stage_.objects()) {
            const auto& b=o.visual.bounds;
            if(!o.enabled||!o.visual.collidable||b.y<=y||!b.intersects(from))continue;
            if(o.kind==ObjectKind::Static||(o.kind==ObjectKind::Platform&&feet<=b.y+b.height))
                to.y=(std::min)(to.y,b.y-player_height);
        }
        for(const auto& o:stage_.objects())
            if(blocks(o)&&o.visual.bounds.intersects(to)&&!o.visual.bounds.intersects(from))return;
        y=to.y;
    }
    // For a stage with no start point: the leftmost ground with room for the
    // player. Ground with more ground underneath is a ceiling or a ledge, and a
    // narrow piece with a long drop beside it is a wall; neither is a place to
    // start while there is something lower. A lift is used only as a last resort.
    bool find_start(CheckpointState& out)const {
        struct Spot {scene2d::Bounds on;double x;};
        const double too_high=100; // more than a jump, so there is no way back up
        for(const bool lifts:{false,true}) {
            std::vector<Spot> spots;
            for(const auto& o:stage_.objects()) {
                const auto& b=o.visual.bounds;
                if(!o.enabled||!o.visual.collidable||moves(o)!=lifts)continue;
                if(o.kind!=ObjectKind::Static&&o.kind!=ObjectKind::Platform)continue;
                // Try along the surface, at most 256 places however wide it is.
                const double last=b.x+(std::max)(4.0,b.width-player_width);
                const double stride=(std::max)(player_width*.5,(last-b.x)/256);
                for(double x=b.x+4;x<=last;x+=stride)
                    if(free_spot(x,b.y-player_height)){spots.push_back({b,x});break;}
            }
            const Spot* best=nullptr;
            for(const auto& spot:spots) {
                if(best&&spot.x>=best->x)continue;
                const auto& b=spot.on;
                bool passed_over=false;
                for(const auto& other:spots) {
                    const auto& low=other.on;
                    if(low.y<=b.y)continue;
                    const bool under=low.x<b.x+b.width&&b.x<low.x+low.width;
                    const bool beside=low.x<=b.x+b.width+player_width&&b.x<=low.x+low.width+player_width;
                    const bool wall=b.width<=64&&b.height>b.width&&low.y-b.y>too_high;
                    if(under||(wall&&beside)){passed_over=true;break;}
                }
                if(!passed_over)best=&spot;
            }
            if(best){out.x=best->x;out.y=best->on.y-player_height;return true;}
        }
        return false;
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
    // A fall or a death fades the stage out; the player is put back at the
    // checkpoint while it is dark, and the stage fades in again around them.
    // A death or fall while the stage is still fading in after the last one
    // starts the next fade at once, from as dark as the screen already is, so
    // the screen does not flash back to full brightness first.
    bool begin_respawn() {
        double dark=0;
        if(transition_.busy()) {
            const auto now=transition_.snapshot();
            if(now.state!=TransitionState::Entering)return true;
            dark=1-now.progress;
            if(!transition_.finish())return false;
        }
        StageTransitionRequest request;
        request.target_stage=2;request.kind=TransitionKind::FadeThroughBlack;request.duration=respawn_fade;
        if(!transition_.begin(1,request))return respawn(); // the stage can always be put back without the fade
        for(double left=dark*respawn_fade;left>0&&transition_.snapshot().state==TransitionState::Exiting;left-=.25)
            if(!transition_.advance((std::min)(left,.25)))return false;
        return true;
    }
    // Runs the fade while one is in progress. Returns true when the step was
    // spent on it, so the world itself does not move while fading out.
    bool advance_transition(double dt,bool& ok) {
        ok=true;
        if(!transition_.busy())return false;
        const auto state=transition_.snapshot().state;
        // Presses made while the screen goes dark are dropped, so the player
        // does not jump, swing or cast the moment they reappear.
        if(state==TransitionState::Exiting||state==TransitionState::Loading)
            jump_pending_=attack_pending_=shield_pending_=heal_pending_=false;
        if(state==TransitionState::Exiting){ok=transition_.advance(dt);return true;}
        if(state==TransitionState::Loading){
         const bool placed=respawn();
         ok=transition_.complete_load(placed)&&placed;
         return true;
        }
        if(state==TransitionState::Entering){
         ok=transition_.advance(dt);
         if(ok&&transition_.snapshot().progress>=1)ok=transition_.finish();
         return false; // the stage runs again while it fades in
        }
        return false;
    }
    bool respawn() {
        if(carrier_){physics_.detach_character_from_platform(player_id);carrier_=0;}
        // Lifts go back to where the stage has them, as at the start: a start
        // point on a lift has it underneath again, and a lift that only goes one
        // way has not left for good.
        for(const auto& saved:loaded_objects_.objects())
            if(moves(saved)&&!stage_.reset_platform(saved))return false;
        CheckpointState point;
        if(!checkpoints_.active(point)||!checkpoints_.respawn(physics_,health_,player_id))return false;
        // Nothing hurts while the stage fades back in, so the player sees where
        // they are before a hazard by the checkpoint can strike again.
        if(!health_.protect(respawn_fade))return false;
        settle(point.x,point.y);
        if(!physics_.set_character_position(player_id,point.x,point.y))return false;
        character_.motion()=platformer::Motion{};
        character_.motion().x=point.x;
        character_.motion().y=point.y;
        ++deaths_;
        return board_lift();
    }
    // A player put down standing on a moving lift (a start point on it) rides
    // it from the first frame. Otherwise the lift only learns of them after
    // that frame's collision, so it moved one frame without them: a fast lift
    // going down or sideways slid out from under them and they fell.
    bool board_lift() {
        if(carrier_)return true;
        const auto body=bounds();
        const double feet=body.y+body.height;
        for(const auto& o:stage_.objects()) {
            if(!o.enabled||o.carrier||!o.visual.collidable||!moves(o))continue;
            const auto& b=o.visual.bounds;
            const double tolerance=1e-9*(std::max)({1.0,std::abs(feet),std::abs(b.y)});
            if(body.x>=b.x+b.width||b.x>=body.x+body.width||std::abs(feet-b.y)>tolerance)continue;
            if(physics_.attach_character_to_platform(stage_,player_id,o.visual.id,body))carrier_=o.visual.id;
            return true;
        }
        return true;
    }
    // Carries whoever is standing on a moving platform, then stops carrying when
    // they step off, so a platform's own movement is not read as the character's.
    bool ride_platforms() {
        const auto support=character_.support_platform();
        if(support==carrier_)return true;
        if(carrier_&&!physics_.detach_character_from_platform(player_id))return false;
        carrier_=0;
        if(support&&physics_.attach_character_to_platform(stage_,player_id,support,bounds()))carrier_=support;
        return true;
    }
    bool step(double dt,double move) {
        if(won_)return effects_.advance(dt);
        bool transition_ok=true;
        if(advance_transition(dt,transition_ok))return transition_ok;
        if(!transition_ok)return false;
        // A player who is down does nothing more: no walking, healing, picking
        // up or winning at 0 health while the stage fades back in. (Before, a
        // death during the fade-in went unseen until it ended, and a heal
        // pressed then failed the update, so the window restarted the stage.)
        if(!health_.alive())return begin_respawn();
        if(!std::isfinite(move))move=0;
        move=std::clamp(move,-1.0,1.0);
        if(move>0.1)facing_=1;
        if(move<-0.1)facing_=-1;

        if(!physics_.advance_platforms_with_passengers(stage_,dt))return false;

        platformer::Input input;
        input.move=move; input.jump_pressed=jump_pending_;
        jump_pending_=false;
        if(!character_.prepare(physics_,tuning(),input,dt))return false;
        if(!physics_.advance(dt)||!character_.resolve_after_world_step(physics_,stage_,dt)){
            character_.cancel(physics_);
            return false;
        }

        if(!ride_platforms())return false;
        if(!stage_.advance_doors(dt)||!stage_.advance_hazards(dt)||
           !health_.advance(dt)||!effects_.advance(dt))return false;
        interact();
        if(attack_pending_){attack_pending_=false;attack();}
        if(!use_abilities(dt))return false;

        PhysicsBridge::CharacterContact contact;
        if(!physics_.query_character_contacts(stage_,player_id,bounds(),dt,contact))return false;
        // contact.hazard_damage is this step's share of the hazard's damage a
        // second. Damage lands in hits with a pause between them, so a hit
        // carries the damage of the pause it starts. Capped at full health, so
        // an extreme rate in a project file is deadly rather than refused.
        if(contact.hazard_damage>0&&ability_.shield_seconds<=0&&
           !health_.apply_damage((std::min)(contact.hazard_damage/dt*hit_pause,health_.maximum())))return false;
        if(!health_.alive()||character_.motion().y>world_h_+40)return begin_respawn();
        return true;
    }
    bool use_abilities(double dt) {
        if(!abilities_.advance(ability_,dt))return false;
        ability_.mana=(std::min)(ability_.max_mana,ability_.mana+mana_per_second*dt);
        platformer::AbilityEvent event;
        if(shield_pending_){
            shield_pending_=false;
            abilities_.cast(ability_,platformer::AbilityKind::Shield,bounds().x,bounds().y,event);
        }
        if(heal_pending_){
            heal_pending_=false;
            // At full health a heal would restore nothing, so it keeps its mana
            // and cooldown for when the player is actually hurt.
            if(health_.current()>=health_.maximum())return true;
            // The ability system keeps its own copy of health; the stage's is the one that counts.
            ability_.health=(std::min)(ability_.max_health,(std::max)(0.0,health_.current()));
            const double before=ability_.health;
            if(abilities_.cast(ability_,platformer::AbilityKind::Heal,bounds().x,bounds().y,event)&&
               !health_.apply_healing(ability_.health-before))return false;
        }
        return true;
    }
    void interact() {
        const auto body=bounds();
        // A pickup that some locked door asks for is a key; any other pickup is
        // a coin. Decided before doors unlock, since unlocking clears the door's
        // key. (Before, a key also counted as a coin, and only the test level's
        // key id showed "Key yes", so a project stage's own key never did.)
        for(auto id:stage_.query(body,ObjectKind::Pickup)) {
            keys_.push_back(id);
            if(opens_a_door(id))has_key_=true;
            else ++coins_;
            stage_.set_enabled(id,false);
        }
        for(const auto& point:checkpoints_.snapshot())
            if(point.id!=checkpoints_.active_id()&&
               body.intersects({point.x,point.y,player_width,player_height}))
                checkpoints_.activate(point.id);
        // A locked door opens once its key has been picked up and the player
        // reaches it. A door with no key opens on contact.
        std::vector<std::pair<std::uint64_t,std::uint64_t>> reached; // door, key
        for(const auto& door:stage_.objects()) {
            if(door.kind!=ObjectKind::Door||door.open||!door.enabled)continue;
            const auto& d=door.visual.bounds;
            if(!body.intersects({d.x-8,d.y,d.width+16,d.height}))continue;
            if(door.required_key&&std::find(keys_.begin(),keys_.end(),door.required_key)==keys_.end())continue;
            reached.push_back({door.visual.id,door.required_key});
        }
        for(const auto& item:reached) {
            stage_.unlock_door(item.first,item.second);
            stage_.set_door_open(item.first,true);
        }
        if(goal_x_>0&&body.x>=goal_x_)won_=true;
    }
    bool opens_a_door(std::uint64_t pickup)const{
        for(const auto& door:stage_.objects())
            if(door.kind==ObjectKind::Door&&door.locked&&door.required_key==pickup)return true;
        return false;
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
    InteractiveStage loaded_objects_;
    StageCheckpointSystem loaded_points_;
    bool loaded_=false;
    std::vector<std::uint64_t> keys_;
    std::uint64_t carrier_=0; // the platform carrying the player, or 0
    double accumulator_=0;
    double world_w_=world_width,world_h_=world_height,goal_x_=1200;
    unsigned coins_=0,deaths_=0;
    int facing_=1;
    bool has_key_=false,won_=false,jump_held_=false,attack_held_=false,
         jump_pending_=false,attack_pending_=false;
    bool shield_held_=false,heal_held_=false,shield_pending_=false,heal_pending_=false;
    platformer::AbilitySystem abilities_;
    platformer::AbilityState ability_;
    static constexpr double mana_per_second=8;
    static constexpr double hit_pause=.75; // seconds between two hits from a hazard
    StageTransitionSystem transition_;
    static constexpr double respawn_fade=0.3;
};

} // namespace mtb::stage
