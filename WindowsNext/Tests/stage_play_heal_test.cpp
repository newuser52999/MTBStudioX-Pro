// Platformer play mode (StagePlay): a heal pressed at full health restores
// nothing, so it must not spend mana or start the heal cooldown. The press is
// dropped rather than saved for later, and a heal still works once hurt.
#include "../Source/Core/stage_play.hpp"
#include <cstdio>
using mtb::stage::StagePlay;
using mtb::stage::PlayInput;
using mtb::platformer::AbilityKind;

static const double dt=1.0/60.0;
static bool frames(StagePlay& game,int count,PlayInput input={}){
    for(int i=0;i<count;++i)if(!game.update(dt,input))return false;
    return true;
}
static bool run_to(StagePlay& game,double x){
    const double direction=x>game.player().x?1:-1;
    for(int i=0;i<600;++i){
        if((direction>0&&game.player().x>=x)||(direction<0&&game.player().x<=x))return true;
        if(!game.update(dt,{direction,false,false}))return false;
    }
    return false;
}
static bool jump(StagePlay& game,double direction){
    if(!game.update(dt,{direction,true,false}))return false;
    for(int i=0;i<180;++i){
        if(!game.update(dt,{direction,false,false}))return false;
        if(game.player().grounded)return frames(game,20);
    }
    return false;
}
#define CHECK(n,cond) do{ if(!(cond)){std::printf("stage play heal check %d failed: health=%.2f mana=%.2f heal cooldown=%.2f\n",n,game.health().current(),game.mana(),game.cooldown(AbilityKind::Heal));return n;} }while(0)

static mtb::stage::InteractiveStage editor_stage(){
    using mtb::stage::InteractiveObject;
    using mtb::stage::ObjectKind;
    mtb::stage::InteractiveStage stage;
    InteractiveObject ground;
    ground.visual.id=1;ground.visual.bounds={0,300,700,40};ground.kind=ObjectKind::Static;
    if(!stage.add(ground))return {};
    return stage;
}

int main(){
    const PlayInput heal{0,false,false,false,true},shield{0,false,false,true,false};
    StagePlay game;

    // Test level, untouched: full health and full mana.
    CHECK(1,game.reset()&&frames(game,30)&&game.health().current()==100&&game.mana()==100);
    CHECK(2,frames(game,1,heal)&&game.mana()==100&&game.cooldown(AbilityKind::Heal)==0);
    // Holding the button and pressing again at full health still costs nothing.
    CHECK(3,frames(game,10,heal)&&frames(game,1)&&frames(game,1,heal)&&
            game.mana()==100&&game.cooldown(AbilityKind::Heal)==0);
    // A shield is unaffected: it is still cast at full health.
    CHECK(4,frames(game,1)&&frames(game,1,shield)&&game.mana()<100&&game.shield_remaining()>2.5);

    // Walk to the spikes the way stage_play_test does, unshielded, and get hurt.
    CHECK(5,game.reset()&&run_to(game,110)&&jump(game,1)&&jump(game,1)&&run_to(game,336));
    CHECK(6,run_to(game,366)&&jump(game,1)&&run_to(game,545)&&run_to(game,600)&&jump(game,1));
    CHECK(7,game.health().current()==100&&game.mana()==100);
    CHECK(8,frames(game,1,heal)&&game.mana()==100&&game.cooldown(AbilityKind::Heal)==0);
    // The full-health press was dropped, not kept: getting hurt afterwards
    // does not trigger a heal by itself.
    CHECK(9,run_to(game,665)&&run_to(game,720)&&game.health().current()<100);
    const double hurt=game.health().current();
    CHECK(10,frames(game,5)&&game.health().current()==hurt&&game.cooldown(AbilityKind::Heal)==0);
    // Hurt: the heal works, spends mana and starts its cooldown.
    const double mana_before=game.mana();
    CHECK(11,frames(game,1,heal)&&game.health().current()>hurt&&
             game.mana()<mana_before&&game.cooldown(AbilityKind::Heal)>0);

    // A project's own stage behaves the same.
    CHECK(12,game.load(editor_stage(),{})&&frames(game,30)&&game.health().current()==100);
    CHECK(13,frames(game,1,heal)&&game.mana()==100&&game.cooldown(AbilityKind::Heal)==0);

    std::puts("stage play heal test passed");
    return 0;
}
