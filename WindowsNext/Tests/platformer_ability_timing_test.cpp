// Platformer abilities over time: cooldowns and the shield end on the same
// frame whatever the frame rate, and summons leave when their time is up so
// their slots free again.
#include "../Source/Core/platformer_abilities.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>

using namespace mtb::platformer;

namespace {
int failures = 0;
void check(bool ok, int id, const char* what) {
    if (!ok) { std::printf("check %d failed: %s\n", id, what); ++failures; }
}
// Frames of dt until `seconds` have passed, with a microsecond of slack.
long frames_for(double seconds, double dt) {
    return static_cast<long>(std::ceil((seconds - 1e-6) / dt));
}
bool same(const AbilityState& a, const AbilityState& b) {
    return a.health == b.health && a.max_health == b.max_health && a.mana == b.mana &&
           a.max_mana == b.max_mana && a.x == b.x && a.y == b.y &&
           a.shield_seconds == b.shield_seconds && a.form == b.form && a.summons == b.summons &&
           a.cooldowns == b.cooldowns && a.summon_seconds == b.summon_seconds;
}
AbilityState full() {
    AbilityState s;
    s.max_mana = s.mana = 1e9;
    return s;
}
const AbilitySpec defaults[] = {{12,0.35,0,20},{18,4,3,0},{20,6,0,25},{15,2,0,0},{25,8,0,0},{30,10,12,1}};
} // namespace

int main() {
    const AbilitySystem abilities;
    const double rates[] = {1.0/30, 1.0/50, 1.0/60, 1.0/75, 1.0/90, 1.0/120,
                            1.0/144, 1.0/165, 1.0/240, 0.016, 0.01, 0.0125};

    // 1. Each cooldown lasts exactly ceil(cooldown/dt) frames at every rate.
    for (double dt : rates)
        for (unsigned k = 0; k < static_cast<unsigned>(AbilityKind::Count); ++k) {
            const auto kind = static_cast<AbilityKind>(k);
            AbilityState s = full();
            s.health = 1;
            AbilityEvent e;
            const double target = kind == AbilityKind::Transform ? 3 : 0;
            if (!abilities.cast(s, kind, target, 0, e)) { check(false, 1, "first cast"); continue; }
            long frames = 0;
            while (s.cooldowns[k] > 0 && frames < 100000) {
                if (!abilities.advance(s, dt)) break;
                ++frames;
            }
            if (frames != frames_for(defaults[k].cooldown, dt)) {
                std::printf("  kind %u dt %.6f: %ld frames, expected %ld\n", k, dt, frames,
                            frames_for(defaults[k].cooldown, dt));
                check(false, 2, "cooldown frame count");
            }
            check(abilities.cast(s, kind, target, 0, e), 3, "cast again once the cooldown is over");
        }

    // 2. The shield lasts ceil(3/dt) frames at every rate.
    for (double dt : rates) {
        AbilityState s = full();
        AbilityEvent e;
        check(abilities.cast(s, AbilityKind::Shield, 0, 0, e), 4, "shield cast");
        long frames = 0;
        while (s.shield_seconds > 0 && frames < 100000 && abilities.advance(s, dt)) ++frames;
        check(frames == frames_for(3, dt), 5, "shield frame count");
    }

    // 3. Summons: 16 at most, and they leave after 12 s, oldest first.
    {
        // No cooldown here, so one summon a second is allowed.
        AbilitySystem quick;
        check(quick.configure(AbilityKind::Summon, {30, 0, 12, 1}), 6, "configure summon");
        AbilityState s = full();
        AbilityEvent e;
        for (int i = 0; i < 16; ++i) {
            check(quick.cast(s, AbilityKind::Summon, 0, 0, e), 6, "summon");
            check(s.summons == static_cast<unsigned>(i + 1), 7, "summon count");
            for (int f = 0; f < 15; ++f) check(quick.advance(s, 1.0/60), 8, "advance");  // 0.25 s apart
        }
        check(!quick.cast(s, AbilityKind::Summon, 0, 0, e), 9, "a 17th summon is refused");
        // 4 s have passed. At 12.6 s the summons made at 0, 0.25 and 0.5 s are gone.
        for (int f = 0; f < 516; ++f) quick.advance(s, 1.0/60);
        check(s.summons == 13, 10, "the three oldest summons left");
        for (unsigned i = 1; i < s.summons; ++i)
            check(s.summon_seconds[i - 1] <= s.summon_seconds[i], 11, "oldest first");
        for (unsigned i = s.summons; i < s.summon_seconds.size(); ++i)
            check(s.summon_seconds[i] == 0, 12, "free slots cleared");
        check(quick.cast(s, AbilityKind::Summon, 0, 0, e) && s.summons == 14, 13, "a freed slot is used");
        for (int f = 0; f < 13 * 60; ++f) quick.advance(s, 1.0/60);
        check(s.summons == 0, 14, "every summon leaves");
        // Twelve seconds to the frame: at 60 Hz it is gone on frame 720.
        check(quick.cast(s, AbilityKind::Summon, 0, 0, e), 15, "summon again");
        for (int f = 0; f < 719; ++f) quick.advance(s, 1.0/60);
        check(s.summons == 1, 16, "still there on frame 719");
        quick.advance(s, 1.0/60);
        check(s.summons == 0, 17, "gone on frame 720");
    }

    // 4. A summon must have a lifetime; bad state is refused untouched.
    {
        AbilitySystem custom;
        check(!custom.configure(AbilityKind::Summon, {30, 10, 0, 1}), 18, "summon without lifetime refused");
        check(custom.configure(AbilityKind::Summon, {30, 10, 1, 1}), 19, "summon with lifetime kept");
        check(custom.configure(AbilityKind::Shield, {18, 4, 0, 0}), 20, "zero duration still fine for others");
        AbilityState s = full();
        s.summons = 17;
        check(!abilities.advance(s, 0.01) && s.summons == 17, 21, "too many summons refused");
        s.summons = 2; s.summon_seconds[0] = 1; s.summon_seconds[1] = std::nan("");
        check(!abilities.advance(s, 0.01) && s.summon_seconds[0] == 1, 22, "NaN summon time refused untouched");
        s.summon_seconds[1] = -1;
        check(!abilities.advance(s, 0.01) && s.summon_seconds[0] == 1, 23, "negative summon time refused");
    }

    // 5. Random play: random frame times and casts keep every timer in range.
    {
        std::mt19937 rng(20261219);
        std::uniform_real_distribution<double> dtd(1e-4, 0.25), xd(-1e4, 1e4), u(0, 1);
        for (int run = 0; run < 200; ++run) {
            AbilityState s;
            s.max_mana = s.mana = 100 + 400 * u(rng);
            s.health = 1 + 99 * u(rng);
            AbilityEvent e;
            for (int f = 0; f < 2000; ++f) {
                const auto kind = static_cast<AbilityKind>(rng() % static_cast<unsigned>(AbilityKind::Count));
                const double tx = kind == AbilityKind::Transform ? static_cast<double>(rng() % 8) : xd(rng);
                const AbilityState before = s;
                if (u(rng) < 0.3 && !abilities.cast(s, kind, tx, xd(rng), e)) {
                    check(same(before, s), 24, "refused cast changes nothing");
                }
                const double dt = u(rng) < 0.1 ? 0.25 : dtd(rng);
                if (!abilities.advance(s, dt)) { check(false, 25, "advance refused valid state"); break; }
                s.mana = std::min(s.max_mana, s.mana + 20 * dt);
                bool ok = s.summons <= 16 && s.shield_seconds >= 0 && s.shield_seconds <= 3;
                for (unsigned k = 0; k < s.cooldowns.size(); ++k)
                    ok = ok && s.cooldowns[k] >= 0 && s.cooldowns[k] <= defaults[k].cooldown &&
                         (s.cooldowns[k] == 0 || s.cooldowns[k] >= 1e-6);
                for (unsigned i = 0; i < s.summons; ++i)
                    ok = ok && s.summon_seconds[i] >= 1e-6 && s.summon_seconds[i] <= 12 &&
                         (i == 0 || s.summon_seconds[i - 1] <= s.summon_seconds[i]);
                for (unsigned i = s.summons; i < 16; ++i) ok = ok && s.summon_seconds[i] == 0;
                if (!ok) { check(false, 26, "timers out of range"); break; }
            }
        }
    }

    if (failures) { std::printf("%d failures\n", failures); return 1; }
    std::puts("platformer_ability_timing_test: ok");
    return 0;
}
