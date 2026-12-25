// damage_and_emit: refused hits change nothing; an accepted hit that breaks
// the crate always reports success and adds as much debris as still fits.
// (Contract from claude-physics-development 088333e: debris is only a look,
// so a full effect list no longer blocks the hit. Before that, the
// reconciliation branch refused the hit outright when 12 pieces did not fit.)
#include "../Source/Core/stage_effects.hpp"

int main()
{
    using namespace mtb::stage;

    InteractiveStage stage;
    InteractiveObject object;
    object.visual.id = 41U;
    object.visual.bounds = {0.0, 0.0, 10.0, 10.0};
    object.kind = ObjectKind::Destructible;
    object.health = 5U;
    if (!stage.add(object)) {
        return 1;
    }

    StageEffects effects;
    if (!effects.set_capacity(1U)) {
        return 2;
    }

    // Refused hits: zero damage and an unknown id leave the crate untouched.
    if (effects.damage_and_emit(stage, 41U, 0U) || effects.damage_and_emit(stage, 999U, 5U)) {
        return 3;
    }
    const InteractiveObject* unchanged = stage.find(41U);
    if (unchanged == nullptr || unchanged->health != 5U ||
        !unchanged->enabled || effects.size() != 0U) {
        return 4;
    }

    // Room for one piece only: the crate breaks, the call succeeds, one piece.
    if (!effects.damage_and_emit(stage, 41U, 5U)) {
        return 5;
    }
    const InteractiveObject* destroyed = stage.find(41U);
    if (destroyed == nullptr || destroyed->health != 0U ||
        destroyed->enabled || effects.size() != 1U) {
        return 6;
    }

    // A second hit on the broken crate is refused and adds nothing.
    if (effects.damage_and_emit(stage, 41U, 5U) || effects.size() != 1U) {
        return 7;
    }

    // Full room: the usual twelve pieces.
    InteractiveObject second = object;
    second.visual.id = 42U;
    if (!stage.add(second) || !effects.set_capacity(64U)) {
        return 8;
    }
    if (!effects.damage_and_emit(stage, 42U, 9U) || effects.size() != 13U) {
        return 9;
    }

    return 0;
}
