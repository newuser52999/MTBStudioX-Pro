#include "../Source/Core/stage_play.hpp"
#include <algorithm>
#include <cstdio>
using mtb::stage::StagePlay;
using mtb::stage::PlayInput;

static const double dt=1.0/60.0;
static bool frames(StagePlay& game,int count,PlayInput input={}){
    for(int i=0;i<count;++i)if(!game.update(dt,input))return false;
    return true;
}
// Holds a direction until the player passes x (or gives up).
static bool run_to(StagePlay& game,double x){
    const double direction=x>game.player().x?1:-1;
    for(int i=0;i<600;++i){
        if((direction>0&&game.player().x>=x)||(direction<0&&game.player().x<=x))return true;
        if(!game.update(dt,{direction,false,false}))return false;
    }
    return false;
}
// Jumps while holding a direction, until back on a surface.
static bool jump(StagePlay& game,double direction){
    if(!game.update(dt,{direction,true,false}))return false;
    for(int i=0;i<180;++i){
        if(!game.update(dt,{direction,false,false}))return false;
        if(game.player().grounded)return frames(game,20);
    }
    return false;
}
#define CHECK(n,cond) do{ if(!(cond)){std::printf("stage play check %d failed at x=%.1f y=%.1f\n",n,game.player().x,game.player().y);return n;} }while(0)

// Builds a stage the way the editor saves one into the project.
static mtb::stage::InteractiveStage editor_stage(){
    using mtb::stage::InteractiveObject;
    using mtb::stage::ObjectKind;
    mtb::stage::InteractiveStage stage;
    auto piece=[&](std::uint64_t id,ObjectKind kind,double x,double y,double w,double h){
        InteractiveObject object;
        object.visual.id=id;object.visual.bounds={x,y,w,h};object.kind=kind;
        return stage.add(object);
    };
    if(!piece(1,ObjectKind::Static,0,300,700,40)||         // ground up to a pit
       !piece(2,ObjectKind::Static,800,300,400,40)||       // ground past it
       !piece(3,ObjectKind::Platform,150,240,200,12)||
       !piece(4,ObjectKind::Pickup,210,214,16,16)||        // the door's key
       !piece(5,ObjectKind::Door,640,140,20,160)||
       !stage.configure_door(5,true,4))return {};
    return stage;
}

int main(){
    StagePlay game;
    CHECK(1,game.reset());
    CHECK(2,frames(game,30)&&game.player().grounded&&game.health().current()==100);

    // Walking into the pit costs a life and respawns at the start.
    for(int i=0;i<600&&game.deaths()==0;++i)CHECK(3,game.update(dt,{1,false,false}));
    CHECK(4,game.deaths()==1&&game.player().x<60&&game.health().current()==100);

    // Without the key the door stays shut.
    CHECK(5,game.reset()&&run_to(game,380)&&jump(game,1)&&game.player().x>500);
    CHECK(6,run_to(game,590)&&jump(game,1)&&game.deaths()==0);
    CHECK(7,frames(game,180,{1,false,false})&&game.player().x<=796.5&&!game.has_key());

    // Full route: two ledges, key, pit, checkpoint, spikes, door, crate, goal.
    CHECK(8,game.reset()&&run_to(game,110)&&jump(game,1)&&game.player().y<210&&game.coins()==1);
    CHECK(9,jump(game,1)&&game.player().y<150);
    CHECK(10,run_to(game,336)&&game.has_key()&&frames(game,20));
    CHECK(11,run_to(game,366)&&jump(game,1)&&game.player().x>500&&game.deaths()==0);
    CHECK(12,run_to(game,545)&&frames(game,20)&&game.checkpoint()==StagePlay::checkpoint_id);
    CHECK(13,run_to(game,600)&&jump(game,1)&&game.health().current()==100);

    // Standing in the spikes hurts, with a pause between hits.
    CHECK(14,run_to(game,665)&&frames(game,30)&&game.health().current()<100&&game.health().current()>=50);
    CHECK(15,run_to(game,720)&&frames(game,20));

    // The key opens the door; the crate blocks until broken with two attacks.
    CHECK(16,frames(game,150,{1,false,false})&&game.player().x>850);
    CHECK(17,game.player().x<=916.5);
    CHECK(18,frames(game,1,{0,false,true})&&frames(game,5)&&game.stage().find(StagePlay::crate_id)->health==25);
    CHECK(19,frames(game,1,{0,false,true})&&!game.stage().find(StagePlay::crate_id)->enabled&&game.effects().size()>0);
    CHECK(20,run_to(game,1199)&&frames(game,30,{1,false,false})&&game.won());

    // Bad time input is rejected without breaking the level.
    CHECK(21,!game.update(-1,{})&&game.reset()&&!game.won()&&game.coins()==0);

    // A stage built in the editor is played with its own objects.
    {
        auto stage=editor_stage();
        CHECK(24,stage.objects().size()==5);
        mtb::stage::StageCheckpointSystem points;
        CHECK(25,points.add(7,20,252)&&points.activate(7));
        CHECK(26,game.load(stage,points));
        CHECK(27,frames(game,30)&&game.player().grounded&&game.checkpoint()==7);
        CHECK(28,game.world_w()>=1200&&!game.won());
        // Its key sits on its platform, and opens its door.
        CHECK(29,run_to(game,110)&&jump(game,1)&&game.player().y<240&&game.has_key()&&game.coins()==0);
        CHECK(30,run_to(game,600)&&frames(game,60,{1,false,false}));
        CHECK(31,game.stage().find(5)->open&&!game.stage().find(5)->locked);
        // The test level's goal line does not apply to a stage from the editor.
        CHECK(32,frames(game,25,{1,false,false})&&game.player().x>660&&!game.won()&&game.deaths()==0);
        // Falling into its pit returns the player to its own checkpoint.
        for(int i=0;i<600&&game.deaths()==0;++i)CHECK(33,game.update(dt,{1,false,false}));
        CHECK(34,game.deaths()==1&&game.player().x<40&&game.checkpoint()==7);
        // A stage with no checkpoint starts the player on its leftmost surface.
        CHECK(35,game.load(stage,{})&&frames(game,30)&&game.player().grounded&&game.player().y<300);
        // An empty stage is refused, and the test level still loads after it.
        CHECK(36,!game.load({},{})&&game.reset()&&frames(game,30)&&game.player().grounded);
    }

    // A moving platform carries whoever is standing on it.
    {
        using mtb::stage::InteractiveObject;
        using mtb::stage::ObjectKind;
        mtb::stage::InteractiveStage stage;
        auto piece=[&](std::uint64_t id,ObjectKind kind,double x,double y,double w,double h){
            InteractiveObject object;
            object.visual.id=id;object.visual.bounds={x,y,w,h};object.kind=kind;
            return stage.add(object);
        };
        bool built=piece(1,ObjectKind::Static,0,300,1000,40);
        built=built&&piece(2,ObjectKind::Platform,200,240,160,12);
        CHECK(37,built);
        CHECK(38,stage.configure_platform(2,200,240,600,240,60,true)); // a lift that returns
        mtb::stage::StageCheckpointSystem points;
        CHECK(39,points.add(1,210,192)&&points.activate(1)); // standing on the lift
        CHECK(40,game.load(stage,points)&&frames(game,30));
        CHECK(41,game.player().grounded&&game.carrier()==2);

        // Standing still, the player travels exactly as far as the lift does.
        const double boarded=game.player().x,from=game.stage().find(2)->visual.bounds.x;
        CHECK(42,frames(game,60)&&game.player().grounded&&game.carrier()==2);
        const double carried=game.player().x-boarded,travelled=game.stage().find(2)->visual.bounds.x-from;
        CHECK(43,travelled>40&&carried>travelled-1&&carried<travelled+1);

        // Jumping off ends the ride, and the ground below does not move.
        CHECK(44,jump(game,0)&&game.carrier()==0&&game.player().y>240);
        const double standing=game.player().x;
        CHECK(45,frames(game,60)&&game.player().x==standing&&game.carrier()==0);
    }

    // Abilities: a shield keeps the spikes from hurting, mana pays for it and
    // comes back, and a heal restores health once per cooldown.
    {
        using mtb::platformer::AbilityKind;
        const PlayInput shield{0,false,false,true,false},heal{0,false,false,false,true};
        CHECK(48,game.reset()&&run_to(game,110)&&jump(game,1)&&jump(game,1)&&run_to(game,336));
        CHECK(49,run_to(game,366)&&jump(game,1)&&run_to(game,545)&&run_to(game,600)&&jump(game,1));
        CHECK(50,game.health().current()==100&&game.mana()==100);
        CHECK(51,frames(game,1,shield)&&game.shield_remaining()>2.5&&game.mana()<100);
        CHECK(52,run_to(game,665)&&frames(game,20)&&game.health().current()==100);   // spikes, shielded
        CHECK(53,run_to(game,720)&&frames(game,200)&&game.shield_remaining()==0);
        const double rested=game.mana();
        CHECK(54,rested>90);                                                           // mana came back
        CHECK(55,run_to(game,665)&&run_to(game,720)&&game.health().current()<100);     // no shield now
        const double hurt=game.health().current();
        CHECK(56,frames(game,1,heal)&&game.health().current()>hurt&&game.cooldown(AbilityKind::Heal)>0);
        const double healed=game.health().current();
        CHECK(57,frames(game,2)&&frames(game,1,heal)&&game.health().current()==healed); // cooling down
        // Holding a button casts once; each press casts again once it is ready.
        CHECK(58,frames(game,600)&&frames(game,30,shield)&&game.shield_remaining()>2.4);
        CHECK(59,game.reset()&&game.mana()==100&&game.shield_remaining()==0);
    }

    // A fall fades the stage out, puts the player back while it is dark, and
    // fades in again; the world holds still while it goes dark.
    {
        CHECK(60,game.reset()&&game.fade()==0);
        CHECK(61,frames(game,30)&&game.player().grounded); // then walk into the pit, as in check 3
        double darkest=0,frozen_y=-1;bool held_still=true;int frames_dark=0;
        unsigned deaths_seen=0;
        for(int i=0;i<600&&!(game.deaths()==1&&game.fade()==0);++i){
            const double before=game.player().y;
            CHECK(62,game.update(dt,{1,false,false}));
            if(game.fade()>0&&game.deaths()==0){
                if(frozen_y>=0&&game.player().y!=before)held_still=false;
                frozen_y=game.player().y;
            }
            if(game.fade()>=1)++frames_dark;
            darkest=(std::max)(darkest,game.fade());
            deaths_seen=game.deaths();
        }
        CHECK(63,darkest>=1&&frames_dark>=1&&held_still);
        CHECK(64,deaths_seen==1&&game.fade()==0&&game.health().current()==100);
        CHECK(65,game.player().x<150); // back near the start, already moving as it fades in
    }

    // A ledge is passed through from below and landed on from above.
    CHECK(46,game.reset()&&run_to(game,200)&&frames(game,30)&&game.player().grounded&&game.player().y>260);
    CHECK(47,jump(game,0)&&game.player().y<210&&game.player().y>195&&game.player().grounded);
    return 0;
}
