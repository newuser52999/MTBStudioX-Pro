// Platformer play mode (StagePlay): what happens between a death and the
// player coming back. A player at 0 health does nothing (no walking, healing,
// picking up), a heal pressed while down never fails the update (before, it
// did, and the window restarted the whole stage), nothing hurts while the
// stage fades back in, and a fall during the fade-in starts the next fade at
// once from as dark as the screen already is.
#include "../Source/Core/stage_generation.hpp"
#include "../Source/Core/stage_play.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
using mtb::stage::InteractiveObject;
using mtb::stage::InteractiveStage;
using mtb::stage::ObjectKind;
using mtb::stage::PlayInput;
using mtb::stage::StageCheckpointSystem;
using mtb::stage::StagePlay;

static const double dt=1.0/60.0;
static bool piece(InteractiveStage& stage,std::uint64_t id,ObjectKind kind,double x,double y,double w,double h){
    InteractiveObject object;
    object.visual.id=id;object.visual.bounds={x,y,w,h};object.kind=kind;
    return stage.add(object);
}
struct Rng{std::uint64_t s;std::uint32_t next(){s^=s<<13;s^=s>>7;s^=s<<17;return std::uint32_t(s>>11);}};

// What one frame did, against the frame before it.
struct Watch {
    double x=0,y=0;unsigned deaths=0,coins=0;bool key=false,first=true;
    // Returns 0, or the number of the broken rule.
    int frame(const StagePlay& game,bool was_down) {
        int bad=0;
        if(!first&&was_down&&game.deaths()==deaths) {
            if(game.player().x!=x||game.player().y!=y)bad=1;      // moved while down
            else if(game.coins()!=coins||game.has_key()!=key)bad=2; // picked up while down
        }
        if(!first&&game.deaths()==deaths+1&&game.health().current()>0&&
           game.health().invulnerability_remaining()<=0)bad=3;        // came back unprotected
        if(game.health().current()<0||game.health().current()>game.health().maximum())bad=4;
        x=game.player().x;y=game.player().y;deaths=game.deaths();coins=game.coins();key=game.has_key();first=false;
        return bad;
    }
};

#define CHECK(n,cond) do{ if(!(cond)){std::printf("stage play respawn check %d failed: frame=%d health=%.2f deaths=%u fade=%.3f x=%.2f y=%.2f\n",n,frame,game.health().current(),game.deaths(),game.fade(),game.player().x,game.player().y);return n;} }while(0)

int main(){
    StagePlay game;
    int frame=0;
    // A start point standing in a deadly hazard (the editors refuse this; a
    // project file can hold it). Heal is pressed every other frame throughout.
    {
        InteractiveStage stage;StageCheckpointSystem points;
        CHECK(1,piece(stage,1,ObjectKind::Static,0,300,700,40)&&piece(stage,2,ObjectKind::Hazard,30,284,60,16)&&
                stage.configure_hazard(2,200,0,0)&&points.add(1,40,252)&&points.activate(1)&&game.load(stage,points));
        Watch watch;bool down=false;
        unsigned last_deaths=0;bool clear_since=true;
        for(frame=0;frame<900;++frame){
            PlayInput input;input.heal=frame%2==1;
            CHECK(2,game.update(dt,input)); // the old header failed here, in the first fade-in
            CHECK(3,watch.frame(game,down)==0);
            down=game.health().current()<=0;
            if(game.fade()==0)clear_since=true;
            if(game.deaths()!=last_deaths){
                // Each time, the stage faded fully back in before the next death.
                CHECK(4,clear_since);
                clear_since=false;last_deaths=game.deaths();
            }
        }
        CHECK(5,game.deaths()>=10);
    }
    // Back on the same stage, the player walks right out of the hazard while
    // the stage fades in and stays alive.
    {
        InteractiveStage stage;StageCheckpointSystem points;
        CHECK(6,piece(stage,1,ObjectKind::Static,0,300,700,40)&&piece(stage,2,ObjectKind::Hazard,30,284,60,16)&&
                stage.configure_hazard(2,200,0,0)&&points.add(1,40,252)&&points.activate(1)&&game.load(stage,points));
        PlayInput right;right.move=1;
        Watch watch;bool down=false;
        for(frame=0;frame<240;++frame){
            CHECK(7,game.update(dt,right)&&watch.frame(game,down)==0);
            down=game.health().current()<=0;
        }
        CHECK(8,game.deaths()==1&&game.health().current()==100&&game.player().x>200);
    }
    // A start point below the bottom of the world: every return falls straight
    // out again during the fade-in. Each fall starts the next fade at once from
    // as dark as it was, so the screen never comes back to full brightness
    // over a player who is falling out (the old header let the whole fade-in
    // run first, so it reached 0 between falls).
    {
        InteractiveStage stage;StageCheckpointSystem points;
        CHECK(9,piece(stage,1,ObjectKind::Static,300,300,400,40)&&points.add(1,40,390)&&points.activate(1)&&game.load(stage,points));
        double lightest=1;
        for(frame=0;frame<600;++frame){
            CHECK(10,game.update(dt,{}));
            if(game.deaths()>=1)lightest=(std::min)(lightest,game.fade());
            CHECK(11,game.player().y<game.world_h()+40+30);
        }
        CHECK(12,game.deaths()>=10&&lightest>=.4);
    }
    // Seeded random play on generated stages with strong hazards, pickups and
    // a pit: never a failed update, never acting while down, never back
    // without the fade-in's protection.
    Rng rng{0x9e3779b97f4a7c15ull};
    for(int preset=0;preset<3;++preset)for(unsigned seed=1;seed<=40;++seed){
        mtb::stage::StageGenerationRequest request;
        request.preset=static_cast<mtb::stage::GenerationPreset>(preset);request.seed=seed;request.segments=24;
        InteractiveStage stage;
        CHECK(20,mtb::stage::generate_stage(request,stage));
        std::uint64_t id=1000;
        for(int i=0;i<6;++i){
            const double x=40+rng.next()%1400,y=200+rng.next()%240;
            const auto kind=i<3?ObjectKind::Hazard:ObjectKind::Pickup;
            CHECK(21,piece(stage,++id,kind,x,y,20+rng.next()%60,16));
            if(kind==ObjectKind::Hazard)CHECK(22,stage.configure_hazard(id,50+rng.next()%400,0,0));
        }
        CHECK(23,game.load(stage,{}));
        Watch watch;bool down=false;
        for(frame=0;frame<1500;++frame){
            PlayInput input;
            const auto r=rng.next();
            input.move=double(int(r%3)-1);input.jump=(r>>2)%4==0;input.attack=(r>>4)%7==0;
            input.shield=(r>>7)%23==0;input.heal=(r>>12)%3==0;
            CHECK(24,game.update(dt,input));
            CHECK(25,watch.frame(game,down)==0);
            down=game.health().current()<=0;
        }
    }
    std::puts("stage play respawn: ok");
    return 0;
}
