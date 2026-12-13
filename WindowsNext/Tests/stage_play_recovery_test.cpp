// Platformer play mode (StagePlay): recovering after a failed update keeps the
// project's own stage, and presses made while the respawn fade goes dark are
// not acted on when the player reappears.
#include "../Source/Core/stage_play.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
using mtb::stage::StagePlay;
using mtb::stage::PlayInput;
static const double dt=1.0/60.0;
#define CHECK(n,cond) do{ if(!(cond)){std::printf("stage play recovery check %d failed at x=%.1f y=%.1f\n",n,game.player().x,game.player().y);return n;} }while(0)
static bool frames(StagePlay& game,int count,PlayInput input={}){
    for(int i=0;i<count;++i)if(!game.update(dt,input))return false;
    return true;
}
static mtb::stage::InteractiveStage editor_stage(){
    using mtb::stage::InteractiveObject;
    using mtb::stage::ObjectKind;
    mtb::stage::InteractiveStage stage;
    auto piece=[&](std::uint64_t id,ObjectKind kind,double x,double y,double w,double h){
        InteractiveObject object;
        object.visual.id=id;object.visual.bounds={x,y,w,h};object.kind=kind;
        return stage.add(object);
    };
    if(!piece(1,ObjectKind::Static,0,300,700,40)||
       !piece(2,ObjectKind::Static,800,300,400,40)||
       !piece(3,ObjectKind::Platform,150,240,200,12)||
       !piece(4,ObjectKind::Pickup,210,214,16,16))return {};
    return stage;
}
// Walks right into the pit and, once the fade starts, feeds `during` every
// frame until the player is back and the fade has cleared. Records the
// highest point (smallest y) reached after reappearing.
static bool die_pressing(StagePlay& game,PlayInput during,double& highest,int& extra_effects){
    const unsigned before=game.deaths();
    bool fading=false;
    highest=std::numeric_limits<double>::infinity();
    const auto effects_before=game.effects().size();
    for(int i=0;i<900;++i){
        if(game.deaths()>before&&game.fade()==0)break;
        PlayInput input{1,false,false};
        if(game.fade()>0&&game.deaths()==before)fading=true;
        if(fading&&game.deaths()==before){input=during;input.move=0;}
        else if(fading)input=PlayInput{};       // back in the world: hands off
        if(!game.update(dt,input))return false;
        if(game.deaths()>before)highest=(std::min)(highest,game.player().y);
    }
    extra_effects=static_cast<int>(game.effects().size())-static_cast<int>(effects_before);
    return fading&&game.deaths()==before+1&&game.fade()==0;
}
int main(){
    StagePlay game;

    // A failed update on a stage from the project starts that stage again, not
    // the built-in test level.
    auto stage=editor_stage();
    mtb::stage::StageCheckpointSystem points;
    CHECK(1,stage.objects().size()==4&&points.add(7,20,252)&&points.activate(7));
    CHECK(2,game.load(stage,points)&&frames(game,30)&&game.player().grounded);
    CHECK(3,game.goal_x()==0&&game.checkpoint()==7);
    CHECK(4,frames(game,40,{1,false,false})&&game.player().x>60);
    CHECK(5,!game.update(std::numeric_limits<double>::quiet_NaN(),{}));
    CHECK(6,game.recover()&&game.goal_x()==0&&game.checkpoint()==7&&game.player().x<40);
    CHECK(7,game.stage().objects().size()==4&&!game.stage().find(StagePlay::crate_id));
    CHECK(8,frames(game,30)&&game.player().grounded&&game.deaths()==0);
    // The test level recovers to the test level.
    CHECK(9,game.reset()&&frames(game,10)&&game.recover()&&game.goal_x()==1200&&game.stage().find(StagePlay::crate_id));

    // Jump held through the fade-out: no jump on reappearing.
    double highest=0;int extra=0;
    CHECK(10,game.reset()&&frames(game,30)&&game.player().grounded);
    const double ground_y=game.player().y;
    CHECK(11,die_pressing(game,{0,true,false},highest,extra));
    CHECK(12,highest>ground_y-2&&frames(game,30)&&game.player().grounded);
    // A fresh press after reappearing still jumps.
    CHECK(13,frames(game,1,{0,true,false})&&frames(game,10)&&game.player().y<ground_y-20);
    CHECK(14,frames(game,90)&&game.player().grounded);

    // Shield, heal and attack pressed in the dark are dropped too.
    CHECK(15,game.reset()&&frames(game,600)&&game.mana()==100);
    CHECK(16,die_pressing(game,{0,false,true,true,true},highest,extra));
    CHECK(17,game.shield_remaining()==0&&game.mana()==100&&extra==0);
    CHECK(18,game.cooldown(mtb::platformer::AbilityKind::Heal)==0);
    // ...and work again when pressed afterwards.
    CHECK(19,frames(game,1,{0,false,false,true})&&frames(game,1)&&game.shield_remaining()>0&&game.mana()<100);
    std::printf("stage play recovery passed\n");
    return 0;
}
