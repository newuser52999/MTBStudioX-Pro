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

    // A new match must not inherit stage-local finishers or lingering effects.
    if (!runtime.reset(TeamSize::Solo, 150, true)) return 11;
    if (runtime.finishers().size() != 0U || runtime.effects().size() != 0U)
        return 12;
    if (runtime.actor_entered({0,0,10,10})) return 13;
    if (!runtime.add_finisher(mtb::stage::FinisherKind::Ice, 2, 2, 1, 0))
        return 14;
    if (!runtime.actor_entered({0,0,10,10})) return 15;
    if (runtime.reset(static_cast<TeamSize>(2U), 150, true)) return 16;
    if (!runtime.finishers().active(1U) || runtime.effects().size() != 16U)
        return 17;
    if (!runtime.reset(TeamSize::Solo, 150, true)) return 18;
    if (runtime.finishers().size() != 0U || runtime.effects().size() != 0U)
        return 19;
    return 0;
}
