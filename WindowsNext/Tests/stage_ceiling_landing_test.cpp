// A body resting against a ceiling must never be put inside it by landing on a
// one-way platform. Before, only a rising lift checked for a solid overhead;
// the landing tolerance (up to 1 px, or 5% of the body's height) also lifts a
// body, so one pressed under a ceiling with its feet just inside a stopped lift
// was snapped up into the ceiling and could then walk through it.
// Also checks, over seeded random stages, that resolved motion never ends in a
// solid it started clear of, and that riding a lift into random ceilings never
// leaves the rider inside one (the same order of calls as StagePlay::step).
#include "../Source/Core/stage_physics_basic.hpp"
#include <cmath>
#include <cstdio>
#include <random>

using namespace mtb::stage;
namespace scene2d = mtb::scene2d;

namespace {

int fail(int code, const char* what) { std::fprintf(stderr, "stage_ceiling_landing_test %d: %s\n", code, what); return code; }

bool solid_hit(const InteractiveStage& stage, const scene2d::Bounds& body) {
    for (const auto& o : stage.objects())
        if (o.kind == ObjectKind::Static && o.visual.bounds.intersects(body)) return true;
    return false;
}

struct World {
    BasicPhysics provider;
    PhysicsBridge bridge;
    bool ready = false;
    World() { ready = bridge.select(PhysicsProvider::MTBX, provider.callbacks()) && bridge.register_character({7, 0, 0, 0, 0}); }
};

InteractiveObject box(std::uint64_t id, ObjectKind kind, scene2d::Bounds b) {
    InteractiveObject o; o.visual.id = id; o.kind = kind; o.visual.bounds = b; return o;
}

} // namespace

int main() {
    World w;
    if (!w.ready) return fail(1, "provider setup");

    // 1. Stopped lift under a ceiling: the body is held at the ceiling's
    //    underside (y 36) and its feet are 0.6 inside the lift's top (55.4).
    {
        InteractiveStage stage;
        if (!stage.add(box(1, ObjectKind::Platform, {0, 55.4, 40, 8})) ||
            !stage.add(box(10, ObjectKind::Static, {0, 30, 40, 6}))) return fail(2, "stage setup");
        const scene2d::Bounds previous{10, 36, 10, 20};
        const scene2d::Bounds desired{10, 37.5, 10, 20};  // falling
        PhysicsBridge::CharacterResolution r;
        if (!w.bridge.resolve_character_motion(stage, 7, previous, desired, 1.0 / 60, r)) return fail(3, "resolve refused");
        if (solid_hit(stage, r.bounds)) return fail(4, "landing tolerance pushed the body into the ceiling");
        if (r.support_platform != 0) return fail(5, "a body with no room above still stood on the lift");
    }
    // 2. The same landing with room overhead still lands within tolerance.
    {
        InteractiveStage stage;
        if (!stage.add(box(1, ObjectKind::Platform, {0, 55.4, 40, 8})) ||
            !stage.add(box(10, ObjectKind::Static, {0, 20, 40, 6}))) return fail(6, "stage setup");
        PhysicsBridge::CharacterResolution r;
        if (!w.bridge.resolve_character_motion(stage, 7, {10, 36, 10, 20}, {10, 37.5, 10, 20}, 1.0 / 60, r)) return fail(7, "resolve refused");
        if (r.support_platform != 1 || !r.grounded || std::abs(r.bounds.y - 35.4) > 1e-9) return fail(8, "tolerance landing lost");
    }
    // 3. A tight fit by rounding only still counts as room.
    {
        InteractiveStage stage;
        // The gap is the body's height less 1e-9; the body sits 0.2 inside the lift.
        if (!stage.add(box(1, ObjectKind::Platform, {0, 56, 40, 8})) ||
            !stage.add(box(10, ObjectKind::Static, {0, 30, 40, 6 + 1e-9}))) return fail(9, "stage setup");
        PhysicsBridge::CharacterResolution r;
        if (!w.bridge.resolve_character_motion(stage, 7, {10, 36.2, 10, 20}, {10, 36.4, 10, 20}, 1.0 / 60, r)) return fail(10, "resolve refused");
        if (r.support_platform != 1 || solid_hit(stage, r.bounds)) return fail(11, "rounding-tight fit refused or entered the ceiling");
    }

    // 4. Random stages of solids and one-way platforms: a move that starts clear
    //    of every solid never ends inside one.
    {
        std::mt19937_64 rng(20261218);
        auto U = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(rng); };
        int tried = 0;
        for (int t = 0; t < 60000; ++t) {
            InteractiveStage stage;
            const int n = 1 + static_cast<int>(rng() % 5);
            for (int i = 0; i < n; ++i)
                stage.add(box(100 + i, rng() % 3 == 0 ? ObjectKind::Platform : ObjectKind::Static,
                              {std::round(U(0, 80)), std::round(U(0, 80)), std::round(U(1, 30)), std::round(U(1, 30))}));
            const scene2d::Bounds previous{U(0, 100), U(0, 100), U(2, 10), U(2, 10)};
            if (solid_hit(stage, previous)) continue;
            scene2d::Bounds desired = previous; desired.x += U(-15, 15); desired.y += U(-15, 15);
            PhysicsBridge::CharacterResolution r;
            if (!w.bridge.resolve_character_motion(stage, 7, previous, desired, 1.0 / 60, r)) return fail(12, "random resolve refused");
            ++tried;
            if (solid_hit(stage, r.bounds)) { std::fprintf(stderr, "case %d\n", t); return fail(13, "random move ended inside a solid"); }
        }
        if (tried < 30000) return fail(14, "too few random cases ran");
    }

    // 5. Riding a lift (straight or slightly slanted, one way or back and forth)
    //    into random ceilings, with gravity, in StagePlay::step's order: carry,
    //    resolve from the last resolved bounds, then ride or step off.
    {
        std::mt19937_64 rng(7);
        auto U = [&](double a, double b) { return std::uniform_real_distribution<double>(a, b)(rng); };
        int rides = 0;
        for (int t = 0; t < 3000; ++t) {
            World ride;
            if (!ride.ready) return fail(15, "ride setup");
            InteractiveStage stage;
            stage.add(box(1, ObjectKind::Platform, {0, 100, 40, 8}));
            if (!stage.configure_platform(1, 0, 100, U(-5, 5), U(0, 90), U(10, 400), rng() % 2 == 0)) return fail(16, "lift setup");
            scene2d::Bounds body{10, 80, 10, 20};
            const int ceilings = static_cast<int>(rng() % 3);
            for (int i = 0; i < ceilings; ++i) {
                auto c = box(10 + i, ObjectKind::Static, {U(-20, 40), U(0, 80), U(2, 30), U(2, 10)});
                if (!c.visual.bounds.intersects(body)) stage.add(c);
            }
            if (!ride.bridge.set_character_position(7, body.x, body.y) ||
                !ride.bridge.attach_character_to_platform(stage, 7, 1, body)) return fail(17, "attach");
            ++rides;
            std::uint64_t carrier = 1;
            double vy = 0;
            for (int f = 0; f < 300; ++f) {
                const double dt = U(0.004, 0.05);
                if (!ride.bridge.advance_platforms_with_passengers(stage, dt)) return fail(18, "carry refused");
                PhysicsBodyState s;
                if (!ride.bridge.read_character(7, s)) return fail(19, "read");
                vy = (std::min)(vy + 900 * dt, 600.0);
                const scene2d::Bounds desired{s.x, s.y + vy * dt, body.width, body.height};
                PhysicsBridge::CharacterResolution r;
                if (!ride.bridge.resolve_character_motion(stage, 7, body, desired, dt, r)) return fail(20, "ride resolve refused");
                if (r.grounded) vy = 0;
                if (!ride.bridge.set_character_position(7, r.bounds.x, r.bounds.y)) return fail(21, "position");
                body = r.bounds;
                if (r.support_platform != carrier) {
                    if (carrier) ride.bridge.detach_character_from_platform(7);
                    carrier = 0;
                    if (r.support_platform && ride.bridge.attach_character_to_platform(stage, 7, r.support_platform, body)) carrier = r.support_platform;
                }
                if (solid_hit(stage, body)) { std::fprintf(stderr, "ride %d frame %d\n", t, f); return fail(22, "lift rider ended inside a ceiling"); }
                if (body.y > 400) break;  // fell off; nothing more to check
            }
        }
        if (rides != 3000) return fail(23, "not every ride ran");
    }
    std::puts("stage_ceiling_landing_test passed");
    return 0;
}
