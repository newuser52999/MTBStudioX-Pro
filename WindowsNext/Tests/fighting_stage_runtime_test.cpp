#include "../Source/Core/fighting_stage_runtime.hpp"
int main() {
    using namespace mtb::fighting;
    FightingStageRuntime runtime;
    if (!runtime.reset(TeamSize::Trio,100,false)) return 1;
    if (!runtime.add_finisher(mtb::stage::FinisherKind::Acid,5,5,1,1)) return 2;
    if (!runtime.actor_entered({0,0,10,10})) return 3;
    if (!runtime.finishers().active(1) || runtime.effects().size()!=16) return 4;
    if (runtime.actor_entered({0,0,10,10})) return 5;
    for (unsigned i=0;i<4;++i) if (!runtime.advance_stage(.25)) return 6;
    if (runtime.finishers().active(1) || runtime.effects().size()!=0) return 7;
    for (unsigned i=0;i<4;++i) if (!runtime.advance_stage(.25)) return 8;
    if (!runtime.actor_entered({0,0,10,10})) return 9;
    if (runtime.match().roster().round().team_size()!=3 || runtime.match().roster().round().active(2)!=0) return 10;
    FightingStageRuntime stepped;
    if (!stepped.step(.01,{0,0,10,10},{20,0,10,10}) || stepped.effects().size()!=0) return 11;
    if (!stepped.add_finisher(mtb::stage::FinisherKind::Lava,25,5,1,1)) return 12;
    if (!stepped.step(.01,{0,0,10,10},{20,0,10,10})) return 13;
    if (!stepped.finishers().active(1) || stepped.effects().size()!=16) return 14;
    if (stepped.step(.5,{0,0,10,10},{20,0,10,10})) return 15;
    const auto sparks=effect_sprites(stepped.effects(),100,2,50,1,6);
    if (sparks.size()!=stepped.effects().size() || sparks[0].texture_id!=100) return 16;
    const auto& particle=stepped.effects().all()[0];
    if (sparks[0].sprite.bounds.x!=particle.x*2-3 || sparks[0].sprite.bounds.y!=50+particle.y-3) return 17;
    return 0;
}
