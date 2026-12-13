#include "../Source/Core/stage_play.hpp"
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

    // A ledge is passed through from below and landed on from above.
    CHECK(22,run_to(game,200)&&frames(game,30)&&game.player().grounded&&game.player().y>260);
    CHECK(23,jump(game,0)&&game.player().y<210&&game.player().y>195&&game.player().grounded);
    return 0;
}
