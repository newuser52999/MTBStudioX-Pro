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
    return 0;
}
