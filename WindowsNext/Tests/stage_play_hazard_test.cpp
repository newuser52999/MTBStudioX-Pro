// Platformer play mode (StagePlay): a hazard hurts at the rate set for it in
// the stage editor ("Damage a second"). Damage lands in hits with a pause
// between them, so one hit carries the damage of the pause it starts.
#include "../Source/Core/stage_play.hpp"
#include <cmath>
#include <cstdio>
#include <limits>
using mtb::stage::InteractiveObject;
using mtb::stage::InteractiveStage;
using mtb::stage::ObjectKind;
using mtb::stage::PlayInput;
using mtb::stage::StageCheckpointSystem;
using mtb::stage::StagePlay;

static const double dt=1.0/60.0;
static bool frames(StagePlay& game,int count,PlayInput input={}){
    for(int i=0;i<count;++i)if(!game.update(dt,input))return false;
    return true;
}
static bool about(double a,double b){return std::abs(a-b)<1e-6;}
static bool piece(InteractiveStage& stage,std::uint64_t id,ObjectKind kind,double x,double y,double w,double h){
    InteractiveObject object;
    object.visual.id=id;object.visual.bounds={x,y,w,h};object.kind=kind;
    return stage.add(object);
}
static const std::uint64_t spikes=2;
// Flat ground with the player's start point standing in a hazard.
static bool build(InteractiveStage& stage,StageCheckpointSystem& points,double damage,
                  double active=0,double inactive=0,double phase=0){
    stage=InteractiveStage{};points=StageCheckpointSystem{};
    return piece(stage,1,ObjectKind::Static,0,300,700,40)&&
           piece(stage,spikes,ObjectKind::Hazard,30,284,60,16)&&
           stage.configure_hazard(spikes,damage,active,inactive,phase)&&
           points.add(1,40,252)&&points.activate(1);
}
#define CHECK(n,cond) do{ if(!(cond)){std::printf("stage play hazard check %d failed: health=%.4f deaths=%u\n",n,game.health().current(),game.deaths());return n;} }while(0)

int main(){
    InteractiveStage stage;
    StageCheckpointSystem points;
    StagePlay game;

    // One hit carries the rate times the pause between hits (0.75 s).
    CHECK(1,build(stage,points,4)&&game.load(stage,points)&&frames(game,2)&&about(game.health().current(),97));
    CHECK(2,build(stage,points,40)&&game.load(stage,points)&&frames(game,2)&&about(game.health().current(),70));

    // Standing in it for six seconds costs the rate times the time, to within
    // one hit, and nothing is lost between hits.
    CHECK(3,build(stage,points,8)&&game.load(stage,points)&&frames(game,30)&&about(game.health().current(),94));
    CHECK(4,frames(game,330)&&game.health().current()<=100-8*6+6+1e-6&&game.health().current()>=100-8*6-6-1e-6&&game.deaths()==0);

    // A hazard strong enough to kill outright does so on the first touch.
    CHECK(5,build(stage,points,200)&&game.load(stage,points)&&frames(game,30)&&game.deaths()==1);

    // Overlapping hazards add up.
    CHECK(6,build(stage,points,8)&&piece(stage,3,ObjectKind::Hazard,40,284,60,16)&&
            stage.configure_hazard(3,4,0,0)&&game.load(stage,points)&&frames(game,2)&&
            about(game.health().current(),91));

    // No damage set: touching it is free, and it starts no pause either.
    CHECK(7,build(stage,points,0)&&game.load(stage,points)&&frames(game,120)&&
            game.health().current()==100&&game.health().invulnerability_remaining()==0);

    // A timed hazard hurts only while it is on: off for the first second here.
    CHECK(8,build(stage,points,20,1,1,1)&&game.load(stage,points)&&frames(game,50)&&game.health().current()==100);
    CHECK(9,frames(game,15)&&about(game.health().current(),85));

    // The shield stops a strong hazard completely; once it runs out, it hurts.
    const PlayInput shield{0,false,false,true,false};
    CHECK(10,build(stage,points,40,1,1,1.5)&&game.load(stage,points)&&frames(game,1,shield)&&
             frames(game,80)&&game.shield_remaining()>0&&game.health().current()==100);
    CHECK(11,frames(game,240)&&game.health().current()<100);

    // A damaged project file can hold any finite rate. That is a deadly hazard,
    // not a play mode that stops with an error.
    CHECK(12,build(stage,points,40));
    auto items=stage.objects();
    for(auto& item:items)if(item.visual.id==spikes)item.damage_per_second=(std::numeric_limits<double>::max)();
    items.push_back(items.back());items.back().visual.id=3;
    CHECK(13,stage.replace_all(items)&&game.load(stage,points)&&frames(game,30)&&game.deaths()==1);

    std::puts("stage play hazard test passed");
    return 0;
}
