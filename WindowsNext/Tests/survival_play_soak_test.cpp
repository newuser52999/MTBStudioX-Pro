// Randomised play for the Survival Horror test level (Source/Core/survival_play.hpp).
// survival_play_test and survival_play_edge_test pin single cases; this one
// plays hundreds of runs of random sticks (NaN and infinities mixed in), walk,
// use and control swaps at uneven frame times (bad ones and long stalls too),
// with the player dropped at random free spots so every room, the key, the
// medkit, the cellar door, the stalker and the exit are reached. Each frame:
//  - an update with a good frame time succeeds; a bad one is refused and
//    changes nothing;
//  - the player and the stalker stay finite, inside the house, and never
//    inside a wall or the closed cellar door;
//  - the stalker never leaves the east wing while the door is closed;
//  - health stays in (0, 100]; being caught at 0 counts one death and puts
//    the player back at the hall start with full health;
//  - the door only opens with the key (which is spent), a taken item stays
//    taken, at most one key and one medkit are ever carried;
//  - once out, the level stays won and nothing moves the player;
//  - a frame never moves the player further than a capped 0.1 s of running;
//  - the physics bridge (MTBX1) is never refused.
#include "../Source/Core/survival_play.hpp"
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <vector>

using namespace mtb::survival;
using mtb::scene2d::Bounds;

namespace {
struct Rng {
    std::uint64_t s;
    std::uint64_t next() {
        std::uint64_t z = (s += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    double unit() { return (next() >> 11) * (1.0 / 9007199254740992.0); }
    double range(double lo, double hi) { return lo + (hi - lo) * unit(); }
    bool chance(double p) { return unit() < p; }
};

constexpr double size = SurvivalPlay::size;
constexpr double eps = 1e-9;

// Overlap deeper than rounding on both axes: really inside, not touching.
bool inside(const Bounds& a, const Bounds& b) {
    const double ox = (std::min)(a.x + a.width, b.x + b.width) - (std::max)(a.x, b.x);
    const double oy = (std::min)(a.y + a.height, b.y + b.height) - (std::max)(a.y, b.y);
    return ox > 1e-7 && oy > 1e-7;
}

bool blocked(const SurvivalPlay& g, const Bounds& body) {
    for (const auto& w : g.walls()) if (inside(body, w)) return true;
    return !g.door_open() && inside(body, g.door());
}

bool in_house(double x, double y) {
    return std::isfinite(x) && std::isfinite(y) && x >= -eps && y >= -eps &&
           x + size <= SurvivalPlay::world_w + eps && y + size <= SurvivalPlay::world_h + eps;
}

// A random free spot, sometimes next to something worth reaching.
bool free_spot(Rng& r, const SurvivalPlay& g, double& x, double& y) {
    for (int tries = 0; tries < 200; ++tries) {
        const double pick = r.unit();
        if (pick < 0.15) { x = 10 + r.range(-0.8, 0.8); y = 10 + r.range(-0.8, 0.6); }          // key
        else if (pick < 0.25) { x = 3 + r.range(-0.8, 0.8); y = 9 + r.range(-0.8, 0.8); }       // medkit
        else if (pick < 0.45) { x = r.range(11.6, 12.4); y = r.range(3.8, 5.6); }               // west of the door
        else if (pick < 0.55) { x = g.stalker().x + r.range(-1.5, 1.5); y = g.stalker().y + r.range(-1.5, 1.5); }
        else if (pick < 0.62) { x = r.range(16.5, 18.2); y = r.range(1, 3); }                   // near the exit
        else { x = r.range(0.5, SurvivalPlay::world_w - 0.5 - size); y = r.range(0.5, SurvivalPlay::world_h - 0.5 - size); }
        if (in_house(x, y) && !blocked(g, {x, y, size, size})) return true;
    }
    return false;
}

struct Snap {
    double x, y, heading, hp, sx, sy;
    unsigned deaths;
    bool door, won;
};
Snap snap(const SurvivalPlay& g) {
    return {g.player().x, g.player().y, g.player().heading, g.health(), g.stalker().x, g.stalker().y,
            g.deaths(), g.door_open(), g.won()};
}
bool same(const Snap& a, const Snap& b) {
    return a.x == b.x && a.y == b.y && a.heading == b.heading && a.hp == b.hp && a.sx == b.sx &&
           a.sy == b.sy && a.deaths == b.deaths && a.door == b.door && a.won == b.won;
}
}  // namespace

#define FAIL(n)                                                                                          \
    do {                                                                                                 \
        std::printf("survival soak check %d failed: run %d frame %d x=%.4f y=%.4f hp=%.1f stalker=%.3f,%.3f door=%d won=%d\n", \
                    n, run, frame, g.player().x, g.player().y, g.health(), g.stalker().x, g.stalker().y,  \
                    int(g.door_open()), int(g.won()));                                                   \
        return n;                                                                                        \
    } while (0)
#define CHECK(n, c) do { if (!(c)) FAIL(n); } while (0)

int main() {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();
    const double max_step = 0.1 + 1.0 / 60.0;  // the cap plus one leftover fixed step
    Rng r{0x5EEDC0DEull};
    unsigned long long frames = 0;
    unsigned doors = 0, wins = 0, deaths = 0, heals = 0, keys = 0, swaps = 0, refused = 0;
    int run = 0, frame = 0;
    SurvivalPlay g;

    for (run = 0; run < 400; ++run) {
        CHECK(1, g.reset());
        CHECK(2, g.player().x == 1.5 && g.player().y == 1.5 && g.health() == 100 && !g.door_open() && !g.won());
        double fastest = r.range(0.5, 6.0);  // how fast this run's stick changes
        SurvivalInput in{};
        for (frame = 0; frame < 900; ++frame) {
            // Now and then drop the player at a random free spot.
            if (r.chance(0.006)) {
                double x, y;
                if (free_spot(r, g, x, y)) g.teleport(x, y);
            }
            // Stick, buttons and the occasional glitch.
            if (r.chance(fastest / 60.0)) {
                in.move_x = r.chance(0.3) ? 0.0 : r.range(-1, 1);
                in.move_y = r.chance(0.3) ? 0.0 : r.range(-1, 1);
                if (r.chance(0.3)) in.move_y = 1;
                in.walk = r.chance(0.2);
            }
            SurvivalInput sent = in;
            if (r.chance(0.01)) sent.move_x = r.chance(0.5) ? nan : (r.chance(0.5) ? inf : -inf);
            if (r.chance(0.01)) sent.move_y = r.chance(0.5) ? nan : (r.chance(0.5) ? inf : -inf);
            sent.use = r.chance(0.08);
            sent.swap_controls = r.chance(0.01);

            double seconds = 1.0 / 60.0;
            const double kind = r.unit();
            if (kind < 0.25) seconds = r.range(0, 1.0 / 30.0);
            else if (kind < 0.27) seconds = r.range(0.1, 3.0);                  // a stall
            else if (kind < 0.28) seconds = 0;
            else if (kind < 0.29) seconds = r.chance(0.5) ? nan : (r.chance(0.5) ? inf : -r.range(1e-6, 1));

            const Snap before = snap(g);
            const auto style = g.style();
            const unsigned keys_before = g.inventory().count(SurvivalPlay::key_id);
            const unsigned kits_before = g.inventory().count(SurvivalPlay::medkit_id);
            std::vector<bool> taken;
            for (const auto& item : g.items()) taken.push_back(item.taken);

            const bool good = std::isfinite(seconds) && seconds >= 0;
            const bool ok = g.update(seconds, sent);
            ++frames;
            if (!good) {
                ++refused;
                CHECK(3, !ok && same(before, snap(g)) && g.style() == style);
                continue;
            }
            CHECK(4, ok);
            if (g.style() != style) ++swaps;

            const auto& p = g.player();
            const Bounds body{p.x, p.y, size, size};
            CHECK(5, std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.heading));
            CHECK(6, in_house(p.x, p.y));
            CHECK(7, !blocked(g, body));
            const auto& s = g.stalker();
            CHECK(8, in_house(s.x, s.y) && !blocked(g, {s.x, s.y, size, size}));
            if (!g.door_open()) CHECK(9, s.x >= 13.5 - eps);

            CHECK(10, g.health() > 0 && g.health() <= 100);
            CHECK(11, g.deaths() == before.deaths || g.deaths() == before.deaths + 1);
            if (g.deaths() != before.deaths) {
                ++deaths;
                // Caught: back at the hall start with full health (the rest of
                // the frame's fixed steps may already move them a little), and
                // the stalker back at its post. The level keeps its progress.
                CHECK(12, std::hypot(p.x - 1.5, p.y - 1.5) <= max_step * 6.0 && g.health() == 100 &&
                              std::hypot(s.x - 15.5, s.y - 8.5) <= max_step * 1.6 + eps);
            } else if (!g.won() || !before.won) {
                // A frame moves the player at most a capped 0.1 s of running.
                CHECK(13, std::hypot(p.x - before.x, p.y - before.y) <= max_step * 6.0);
            }
            if (g.health() > before.hp && g.deaths() == before.deaths) {
                ++heals;
                CHECK(14, g.inventory().count(SurvivalPlay::medkit_id) + 1 == kits_before && g.health() <= 100);
            }

            CHECK(15, before.door <= g.door_open());               // a door never closes again
            if (g.door_open() && !before.door) {
                ++doors;
                CHECK(16, keys_before == 1 && g.inventory().count(SurvivalPlay::key_id) == 0);
            }
            if (g.door_open()) CHECK(17, g.items()[0].taken);
            for (std::size_t i = 0; i < taken.size(); ++i) CHECK(18, !taken[i] || g.items()[i].taken);
            if (g.items()[0].taken && !taken[0]) ++keys;
            CHECK(19, g.inventory().count(SurvivalPlay::key_id) <= 1 && g.inventory().count(SurvivalPlay::medkit_id) <= 1);

            CHECK(20, before.won <= g.won());
            if (g.won() && !before.won) ++wins;
            if (before.won) CHECK(21, p.x == before.x && p.y == before.y && g.health() == before.hp);
            CHECK(22, g.physics() == PhysicsProvider::MTBX1 && g.physics_fallbacks() == 0);
            if (g.won() && r.chance(0.02)) break;  // start the next run sooner
        }
    }
    frame = -1;
    std::printf("survival soak: %d runs, %llu frames, %u refused, %u swaps, %u keys, %u doors, %u heals, %u deaths, %u wins\n",
                run, frames, refused, swaps, keys, doors, heals, deaths, wins);
    // The runs must actually reach the parts of the level they check.
    CHECK(30, keys > 50 && doors > 20 && heals > 20 && deaths > 20 && wins > 10 && swaps > 100);
    return 0;
}
