// Platformer play mode (StagePlay): a lift going up carries whoever stands on
// it, at any speed, and never pushes them into or through a solid ceiling.
#include "../Source/Core/stage_play.hpp"
#include <cmath>
#include <cstdio>
using mtb::stage::InteractiveObject;
using mtb::stage::InteractiveStage;
using mtb::stage::ObjectKind;
using mtb::stage::PlayInput;
using mtb::stage::StageCheckpointSystem;
using mtb::stage::StagePlay;

static const double dt=1.0/60.0;
static const std::uint64_t floor_id=1,lift_id=2,ceiling_id=3;
static bool piece(InteractiveStage& stage,std::uint64_t id,ObjectKind kind,double x,double y,double w,double h){
    InteractiveObject object;
    object.visual.id=id;object.visual.bounds={x,y,w,h};object.kind=kind;
    return stage.add(object);
}
// A floor at y 900 and a lift between y 800 and 100; the player starts at start_y.
static bool build(StagePlay& game,double speed,double start_y,bool ceiling=false,bool lift_first=false){
    InteractiveStage stage;StageCheckpointSystem points;
    const auto lift=[&]{return piece(stage,lift_id,ObjectKind::Platform,30,800,100,12)&&
                               stage.configure_platform(lift_id,30,800,30,100,speed,true);};
    return (!lift_first||lift())&&
           piece(stage,floor_id,ObjectKind::Static,0,900,700,40)&&
           (!ceiling||piece(stage,ceiling_id,ObjectKind::Static,0,400,700,40))&&
           (lift_first||lift())&&
           points.add(1,40,start_y)&&points.activate(1)&&game.load(stage,points);
}
static double lift_top(const StagePlay& game){return game.stage().find(lift_id)->visual.bounds.y;}
static double feet(const StagePlay& game){return game.player().y+StagePlay::player_height;}
static bool riding(const StagePlay& game){
    return game.player().grounded&&game.carrier()==lift_id&&std::abs(feet(game)-lift_top(game))<1e-6;
}
#define CHECK(n,cond) do{ if(!(cond)){std::printf("stage play lift check %d failed: speed=%g feet=%.3f lift=%.3f grounded=%d carrier=%llu\n",n,speed,feet(game),lift_top(game),int(game.player().grounded),static_cast<unsigned long long>(game.carrier()));return n;} }while(0)

int main(){
    for(const double speed:{10.0,20.0,40.0,60.0,120.0,200.0,400.0,1000.0}){
        // Up, over the top and down again: on the lift in every frame.
        StagePlay game;
        CHECK(1,build(game,speed,752));
        const int there_and_back=int(2*700/speed*60);
        for(int i=0;i<there_and_back;++i){
            CHECK(2,game.update(dt,{}));
            CHECK(3,riding(game));
        }
        CHECK(4,game.deaths()==0);
    }
    for(const double speed:{20.0,60.0,200.0,400.0}){
        // Dropping onto a lift that is on its way up lands on it.
        StagePlay game;
        CHECK(5,build(game,speed,500));
        bool landed=false;
        for(int i=0;i<90&&!landed;++i){
            CHECK(6,game.update(dt,{}));
            landed=riding(game);
            CHECK(7,feet(game)<=lift_top(game)+1e-6);
        }
        CHECK(8,landed);
        for(int i=0;i<20;++i){CHECK(9,game.update(dt,{})&&riding(game));}
        // And a jump still leaves it.
        PlayInput jump;jump.jump=true;
        CHECK(10,game.update(dt,jump)&&!game.player().grounded&&game.carrier()==0&&feet(game)<lift_top(game));
    }
    for(const bool lift_first:{false,true})for(const double speed:{20.0,40.0,60.0,200.0,400.0}){
        // A ceiling in the way holds the player; the lift, being a one-way
        // platform, goes on without them and they drop to the floor.
        StagePlay game;
        CHECK(11,build(game,speed,752,true,lift_first));
        const int up=int(700/speed*60);
        double highest=1e9;
        for(int i=0;i<up;++i){
            CHECK(12,game.update(dt,{}));
            highest=(std::min)(highest,game.player().y);
            CHECK(13,game.player().y>=440-1e-6);
        }
        CHECK(14,highest<=441+speed*dt);      // it did carry them up to the ceiling
        CHECK(15,game.carrier()==0);
        for(int i=0;i<90&&!(game.player().grounded&&feet(game)==900);++i){CHECK(16,game.update(dt,{}));}
        CHECK(17,game.deaths()==0);
    }
    for(const double speed:{20.0,60.0,70.0,200.0}){
        // A lift that stops with just enough room under a ceiling keeps its rider.
        InteractiveStage stage;StageCheckpointSystem points;StagePlay game;
        CHECK(22,piece(stage,lift_id,ObjectKind::Platform,30,800,100,12)&&
                 stage.configure_platform(lift_id,30,800,30,448.1,speed,false)&&
                 piece(stage,ceiling_id,ObjectKind::Static,0,360.1,700,40)&&
                 points.add(1,40,752)&&points.activate(1)&&game.load(stage,points));
        for(int i=0;i<int(352/speed*60)+120;++i){CHECK(23,game.update(dt,{})&&riding(game));}
    }
    {
        // Jumping up through a lift from below still passes through it.
        const double speed=20;
        InteractiveStage stage;StageCheckpointSystem points;StagePlay game;
        CHECK(18,piece(stage,floor_id,ObjectKind::Static,0,860,700,40)&&
                 piece(stage,lift_id,ObjectKind::Platform,30,800,100,12)&&
                 stage.configure_platform(lift_id,30,800,30,100,speed,true)&&
                 points.add(1,40,812)&&points.activate(1)&&game.load(stage,points));
        PlayInput jump;jump.jump=true;
        bool passed=false;
        for(int i=0;i<60;++i){
            const double before=feet(game);
            CHECK(19,game.update(dt,jump));
            if(feet(game)<lift_top(game)&&!game.player().grounded)passed=true;
            if(!passed)CHECK(20,before-feet(game)<420*dt+1e-6); // never snapped upwards
        }
        CHECK(21,passed);
    }
    {
        // A project file can hold a lift whose path ends where it starts. It
        // stands still with its rider, and the rest of the stage plays on.
        const double speed=60;
        InteractiveStage stage;StageCheckpointSystem points;StagePlay game;
        CHECK(24,piece(stage,lift_id,ObjectKind::Platform,30,800,100,12)&&
                 stage.configure_platform(lift_id,30,800,30,800,speed,true)&&
                 piece(stage,floor_id,ObjectKind::Platform,300,800,100,12)&&
                 stage.configure_platform(floor_id,300,800,500,800,speed,true)&&
                 points.add(1,40,752)&&points.activate(1)&&game.load(stage,points));
        for(int i=0;i<60;++i)CHECK(25,game.update(dt,{}));
        CHECK(26,riding(game)&&lift_top(game)==800&&game.stage().find(floor_id)->visual.bounds.x>350);
    }
    std::puts("stage play lift: ok");
    return 0;
}
