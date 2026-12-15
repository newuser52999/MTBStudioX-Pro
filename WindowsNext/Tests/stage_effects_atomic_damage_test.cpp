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

    // A destruction burst cannot fit: reject before damaging the object.
    if (effects.damage_and_emit(stage, 41U, 5U)) {
        return 3;
    }
    const InteractiveObject* unchanged = stage.find(41U);
    if (unchanged == nullptr || unchanged->health != 5U ||
        !unchanged->enabled || effects.size() != 0U) {
        return 4;
    }

    if (!effects.set_capacity(12U)) {
        return 5;
    }
    if (!effects.damage_and_emit(stage, 41U, 5U)) {
        return 6;
    }
    const InteractiveObject* destroyed = stage.find(41U);
    if (destroyed == nullptr || destroyed->health != 0U ||
        destroyed->enabled || effects.size() != 12U) {
        return 7;
    }

    return 0;
}
