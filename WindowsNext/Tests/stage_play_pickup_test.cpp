// Keys and coins in platformer play mode. A pickup that a locked door asks for
// is a key and shows "Key yes"; every other pickup is a coin. Before, a key
// also counted as a coin, and only the built-in test level's key id (30) set
// has_key(), so a project stage's own key never showed and a coin that happened
// to have id 30 did.
#include "../Source/Core/stage_play.hpp"
#include <cstdio>
using mtb::stage::StagePlay;
using mtb::stage::PlayInput;
using mtb::stage::InteractiveObject;
using mtb::stage::InteractiveStage;
using mtb::stage::ObjectKind;

static const double dt=1.0/60.0;
static bool frames(StagePlay& game,int count,PlayInput input={}){
    for(int i=0;i<count;++i)if(!game.update(dt,input))return false;
    return true;
}
static bool run_to(StagePlay& game,double x){
    for(int i=0;i<900;++i){
        if(game.player().x>=x)return true;
        if(!game.update(dt,{1,false,false}))return false;
    }
    return false;
}
static bool piece(InteractiveStage& stage,std::uint64_t id,ObjectKind kind,double x,double y,double w,double h){
    InteractiveObject object;
    object.visual.id=id;object.visual.bounds={x,y,w,h};object.kind=kind;
    return stage.add(object);
}
#define CHECK(n,cond) do{ if(!(cond)){std::printf("stage play pickup check %d failed at x=%.1f coins=%u key=%d\n",n,game.player().x,game.coins(),int(game.has_key()));return n;} }while(0)

int main(){
    StagePlay game;
    mtb::stage::StageCheckpointSystem start;
    if(!start.add(1,20,252)||!start.activate(1))return 100;

    // A flat stage: coin 30 (the test level's key id), then the door's key 7,
    // then a second coin, then a door locked with key 7.
    {
        InteractiveStage stage;
        if(!piece(stage,2,ObjectKind::Static,0,300,1200,40)||
           !piece(stage,30,ObjectKind::Pickup,120,280,14,14)||
           !piece(stage,7,ObjectKind::Pickup,260,280,14,14)||
           !piece(stage,8,ObjectKind::Pickup,400,280,14,14)||
           !piece(stage,9,ObjectKind::Door,600,140,20,160)||
           !stage.configure_door(9,true,7))return 101;
        CHECK(1,game.load(stage,start)&&frames(game,20)&&game.player().grounded);
        CHECK(2,run_to(game,140)&&frames(game,2)&&!game.stage().find(30)->enabled);
        CHECK(3,game.coins()==1&&!game.has_key());          // old: key yes
        CHECK(4,run_to(game,280)&&!game.stage().find(7)->enabled);
        CHECK(5,game.has_key()&&game.coins()==1);           // old: no key, 2 coins
        CHECK(6,run_to(game,420)&&game.coins()==2&&game.has_key());
        // The key still opens its door, and the HUD keeps showing it afterwards.
        CHECK(7,frames(game,90,{1,false,false})&&game.stage().find(9)->open&&!game.stage().find(9)->locked);
        CHECK(8,game.has_key()&&game.coins()==2);
        // Restarting forgets both.
        CHECK(9,game.restart()&&game.coins()==0&&!game.has_key()&&game.stage().find(7)->enabled);
    }

    // A pickup named by an unlocked door (or no door) is a coin, not a key.
    {
        InteractiveStage stage;
        if(!piece(stage,2,ObjectKind::Static,0,300,1200,40)||
           !piece(stage,7,ObjectKind::Pickup,120,280,14,14)||
           !piece(stage,9,ObjectKind::Door,600,140,20,160)||
           !stage.configure_door(9,false,7))return 102;
        CHECK(10,game.load(stage,start)&&frames(game,20));
        CHECK(11,run_to(game,140)&&frames(game,2)&&game.coins()==1&&!game.has_key());
    }

    // Two doors share one key: picked up once, it counts once and opens both.
    {
        InteractiveStage stage;
        if(!piece(stage,2,ObjectKind::Static,0,300,1200,40)||
           !piece(stage,7,ObjectKind::Pickup,120,280,14,14)||
           !piece(stage,9,ObjectKind::Door,400,140,20,160)||
           !piece(stage,10,ObjectKind::Door,700,140,20,160)||
           !stage.configure_door(9,true,7)||!stage.configure_door(10,true,7))return 103;
        CHECK(12,game.load(stage,start)&&frames(game,20));
        CHECK(13,run_to(game,140)&&frames(game,2)&&game.has_key()&&game.coins()==0);
        CHECK(14,frames(game,400,{1,false,false})&&game.stage().find(9)->open&&game.stage().find(10)->open);
        CHECK(15,game.player().x>720&&game.coins()==0);
    }

    // The built-in test level: three coins and one key along the full route.
    CHECK(16,game.reset()&&game.coins()==0&&!game.has_key());
    return 0;
}
