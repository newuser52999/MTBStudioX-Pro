// Debris when the effect list is nearly full, and effects that would fly to
// infinity. Before the fix, a crate broken near capacity gave no debris and
// damage_and_emit reported failure although the crate was already gone, and a
// spawn at 1e300 units a second put an effect at inf on the next step.
#include "../Source/Core/stage_effects.hpp"
#include <cmath>
#include <cstdio>

namespace {
int fail(int n, std::size_t size) {
    std::fprintf(stderr, "stage effects capacity check %d failed (size %zu)\n", n, size);
    return n;
}
mtb::stage::InteractiveObject crate(std::uint64_t id, unsigned health) {
    mtb::stage::InteractiveObject o;
    o.visual.id = id;
    o.visual.bounds = {100, 50, 20, 20};
    o.kind = mtb::stage::ObjectKind::Destructible;
    o.health = health;
    return o;
}
} // namespace

int main() {
    using namespace mtb::stage;

    // 1. Five places left: the crate breaks into five pieces and the call succeeds.
    {
        StageEffects fx;
        if (!fx.set_capacity(20)) return fail(1, fx.size());
        if (!fx.burst(EffectKind::Sparks, 1, 0, 0, 15, 10, 1)) return fail(2, fx.size());
        InteractiveStage stage;
        if (!stage.add(crate(5, 10))) return fail(3, fx.size());
        if (!fx.damage_and_emit(stage, 5, 10)) return fail(4, fx.size());
        if (stage.find(5)->enabled || fx.size() != 20 || fx.room() != 0) return fail(5, fx.size());
        std::size_t debris = 0;
        for (const auto& e : fx.all())
            if (e.kind == EffectKind::Debris && e.source_id == 5 && e.x == 110 && e.y == 60) ++debris;
        if (debris != 5) return fail(6, debris);
    }

    // 2. A full list: the crate still breaks, the call still succeeds, no debris.
    {
        StageEffects fx;
        if (!fx.set_capacity(8) || !fx.burst(EffectKind::Smoke, 1, 0, 0, 8, 1, 1)) return fail(7, fx.size());
        InteractiveStage stage;
        if (!stage.add(crate(6, 3))) return fail(8, fx.size());
        if (!fx.damage_and_emit(stage, 6, 50) || stage.find(6)->enabled || fx.size() != 8) return fail(9, fx.size());
        // A second hit on the broken crate changes nothing and says so.
        if (fx.damage_and_emit(stage, 6, 50) || fx.size() != 8) return fail(10, fx.size());
    }

    // 3. A hit that does not break the crate: success, no debris, health down.
    {
        StageEffects fx;
        InteractiveStage stage;
        if (!stage.add(crate(7, 30))) return fail(11, fx.size());
        if (!fx.damage_and_emit(stage, 7, 10) || fx.size() != 0 || stage.find(7)->health != 20) return fail(12, fx.size());
        // Zero damage, an unknown id and a non-destructible object are refused.
        InteractiveObject wall = crate(8, 10);
        wall.kind = ObjectKind::Static;
        if (!stage.add(wall)) return fail(13, fx.size());
        if (fx.damage_and_emit(stage, 7, 0) || fx.damage_and_emit(stage, 99, 5) || fx.damage_and_emit(stage, 8, 5))
            return fail(14, fx.size());
        if (stage.find(7)->health != 20) return fail(15, fx.size());
    }

    // 4. Room for all: the usual twelve pieces.
    {
        StageEffects fx;
        InteractiveStage stage;
        if (!stage.add(crate(9, 1)) || !fx.damage_and_emit(stage, 9, 1) || fx.size() != 12) return fail(16, fx.size());
    }

    // 5. Speeds: the limit itself is accepted, anything faster refused, and
    //    no step ever leaves an effect at a non-finite place.
    {
        StageEffects fx;
        if (!fx.spawn(EffectKind::Energy, 1, 0, 0, StageEffects::max_speed, -StageEffects::max_speed, 10)) return fail(17, fx.size());
        if (fx.spawn(EffectKind::Energy, 1, 0, 0, 1e300, 0, 1) || fx.spawn(EffectKind::Energy, 1, 0, 0, 0, -1e300, 1) ||
            fx.spawn(EffectKind::Energy, 1, 0, 0, std::nextafter(StageEffects::max_speed, 2e6), 0, 1))
            return fail(18, fx.size());
        if (fx.size() != 1) return fail(19, fx.size());
        // A position near the top of double range with the fastest allowed
        // speed and strongest gravity stays finite for its whole life.
        if (!fx.spawn(EffectKind::Fire, 2, 1.7e308, 0, StageEffects::max_speed, 0, 10)) return fail(20, fx.size());
        for (int i = 0; i < 40; ++i) {
            if (!fx.advance(.25, 100000)) return fail(21, fx.size());
            for (const auto& e : fx.all())
                if (!std::isfinite(e.x) || !std::isfinite(e.y) || !std::isfinite(e.vx) || !std::isfinite(e.vy))
                    return fail(22, fx.size());
        }
        // Both lived out their 10 s and are gone.
        if (fx.size() != 0) return fail(23, fx.size());
    }

    // 6. room() follows clear() and a capacity change.
    {
        StageEffects fx;
        if (fx.room() != 4096) return fail(24, fx.room());
        if (!fx.burst(EffectKind::Ice, 1, 0, 0, 4, 1, 1) || fx.room() != 4092) return fail(25, fx.room());
        if (!fx.set_capacity(4) || fx.room() != 0) return fail(26, fx.room());
        fx.clear();
        if (fx.room() != 4) return fail(27, fx.room());
    }
    return 0;
}
