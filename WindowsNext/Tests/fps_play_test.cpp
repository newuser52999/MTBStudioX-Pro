// FPS Engine test level (fps_play.hpp): layout reachability, movement through
// the grid provider, jumping, drone sight/engage/search, tagging, charge,
// vitals and respawn, pickups, and completing the level. Assert-free so it
// still checks under NDEBUG; each failure returns its own code.
#include "../Source/Core/fps_play.hpp"
#include <cmath>
#include <cstdio>
#include <queue>
#include <vector>

using mtb::fps::FpsPlay;
using mtb::fps::FpsPlayInput;

namespace {
bool run(FpsPlay& g, double seconds, const FpsPlayInput& in) {
    for (double t = 0; t < seconds; t += 0.02) if (!g.update(0.02, in)) return false;
    return true;
}
int cell_of(double v) { return static_cast<int>(std::floor(v / FpsPlay::cell)); }
// Every open cell reachable from the start, by 4-way steps.
std::vector<bool> reachable(FpsPlay::Point from) {
    std::vector<bool> seen(FpsPlay::map_w * FpsPlay::map_h, false);
    std::queue<std::pair<int, int>> open;
    open.push({cell_of(from.x), cell_of(from.z)});
    seen[static_cast<std::size_t>(cell_of(from.z) * FpsPlay::map_w + cell_of(from.x))] = true;
    while (!open.empty()) {
        const auto [c, r] = open.front(); open.pop();
        const int dc[4] = {1, -1, 0, 0}, dr[4] = {0, 0, 1, -1};
        for (int k = 0; k < 4; ++k) {
            const int nc = c + dc[k], nr = r + dr[k];
            if (FpsPlay::wall(nc, nr)) continue;
            auto&& flag = seen[static_cast<std::size_t>(nr * FpsPlay::map_w + nc)];
            if (flag) continue;
            flag = true; open.push({nc, nr});
        }
    }
    return seen;
}
bool can_reach(const std::vector<bool>& seen, double x, double z) {
    return seen[static_cast<std::size_t>(cell_of(z) * FpsPlay::map_w + cell_of(x))];
}
}

int main() {
    FpsPlay g;
    // Layout: closed border, everything that matters reachable from the start.
    for (int c = 0; c < FpsPlay::map_w; ++c) if (!FpsPlay::wall(c, 0) || !FpsPlay::wall(c, FpsPlay::map_h - 1)) return 1;
    for (int r = 0; r < FpsPlay::map_h; ++r) if (!FpsPlay::wall(0, r) || !FpsPlay::wall(FpsPlay::map_w - 1, r)) return 2;
    const auto seen = reachable(g.start());
    std::size_t cores = 0;
    for (const auto& item : g.items()) {
        if (!can_reach(seen, item.x, item.z)) return 3;
        if (item.kind == FpsPlay::ItemKind::Core) ++cores;
    }
    if (cores != FpsPlay::cores_needed || !can_reach(seen, g.exit().x, g.exit().z)) return 4;
    if (g.drones().size() != 4) return 5;
    for (const auto& d : g.drones())
        for (const auto& p : d.route)
            if (FpsPlay::blocked(p.x, p.z, FpsPlay::drone_radius) || !can_reach(seen, p.x, p.z)) return 6;

    // Start: full health, shield, a loaded tagger, standing on the floor.
    if (g.vitals().health != 100 || g.vitals().shield != 50) return 7;
    const auto t0 = g.tagger();
    if (!t0 || t0->loaded != 8 || t0->reserve != 24) return 8;
    if (!g.player().body.grounded || g.player().body.foot_position.y != 0) return 9;

    // Walk north (+z at yaw 0) along the open west corridor.
    FpsPlayInput walk;
    walk.controller.move_forward = 1;
    const double z0 = g.player().body.foot_position.z;
    if (!run(g, 1.0, walk)) return 10;
    if (g.player().body.foot_position.z < z0 + 3.5) return 11;
    // Walking into the west wall stops at the wall, never through it.
    if (!g.teleport(3.0, 3.0, -90)) return 12;
    if (!run(g, 2.0, walk)) return 13;
    if (g.player().body.foot_position.x < FpsPlay::cell + g.shape().radius - 1e-9) return 14;

    // Jump: leaves the floor, comes back down.
    if (!g.teleport(3.0, 3.0, 0)) return 15;
    FpsPlayInput jump; jump.controller.jump = true;
    if (!g.update(0.02, jump)) return 16;
    if (!run(g, 0.2, jump)) return 17;
    if (g.player().body.grounded || g.player().body.foot_position.y <= 0.1) return 18;
    if (!run(g, 1.5, FpsPlayInput{})) return 19;
    if (!g.player().body.grounded || g.player().body.foot_position.y != 0) return 20;

    // Mouse look turns the view even between simulation steps.
    const double yaw0 = g.player().controller.yaw_degrees;
    FpsPlayInput look; look.controller.mouse_right = 100;
    if (!g.update(0.001, look)) return 21;
    if (std::abs(g.player().controller.yaw_degrees - (yaw0 + 12)) > 1e-6) return 22;

    // A drone in front, facing away, close enough to be heard: it engages and hits.
    {
        FpsPlay h;
        if (!h.teleport(17.0, 9.0, 90) || !h.place_drone(0, 19.0, 9.0, 90)) return 23;
        // Past the 1.5 s spawn protection.
        if (!run(h, 2.0, FpsPlayInput{})) return 24;
        if (h.drones()[0].brain.snapshot().mode != mtb::fps::NpcMode::Engage) return 25;
        const auto v = h.vitals();
        if (v.shield >= 50 && v.health >= 100) return 26;
        // Two tags switch it off.
        FpsPlayInput shoot; shoot.fire = true;
        if (!run(h, 0.6, shoot)) return 27;
        if (h.drones()[0].active || h.tagged() != 1) return 28;
        if (h.drones()[0].brain.snapshot().mode != mtb::fps::NpcMode::Disabled) return 29;
        const auto t = h.tagger();
        if (!t || t->loaded >= 8) return 30;
    }
    // A wall between player and drone blocks both sight and tags.
    {
        FpsPlay h;
        // Drone in the room east of the wall at column 6, player west of it.
        if (!h.teleport(11.0, 3.0, 90) || !h.place_drone(0, 15.0, 3.0, -90)) return 31;
        if (FpsPlay::clear_line(11.0, 3.0, 15.0, 3.0)) return 32;
        FpsPlayInput shoot; shoot.fire = true;
        if (!run(h, 0.3, shoot)) return 33;
        if (h.drones()[0].hp != 2) return 34;
        if (h.drones()[0].brain.snapshot().mode == mtb::fps::NpcMode::Engage) return 35;
        // But it heard the shot and goes to look.
        if (h.drones()[0].brain.snapshot().mode != mtb::fps::NpcMode::Investigate) return 36;
    }
    // Empty tagger: a reload moves reserve into the loaded charge.
    {
        FpsPlay h;
        if (!h.teleport(3.0, 3.0, 180)) return 37;
        FpsPlayInput shoot; shoot.fire = true;
        if (!run(h, 3.0, shoot)) return 38;
        auto t = h.tagger();
        if (!t || t->loaded != 0 || t->reserve != 24) return 39;
        FpsPlayInput reload; reload.reload = true;
        if (!h.update(0.02, reload) || !h.reloading()) return 40;
        if (!run(h, 1.1, FpsPlayInput{})) return 41;
        t = h.tagger();
        if (!t || t->loaded != 8 || t->reserve != 16 || h.reloading()) return 42;
    }
    // Taken down: respawns at the start after the delay, cores kept.
    {
        FpsPlay h;
        const auto core = h.items().front();
        if (core.kind != FpsPlay::ItemKind::Core) return 43;
        if (!h.teleport(core.x, core.z, 0) || !run(h, 0.04, FpsPlayInput{}) || h.cores() != 1) return 44;
        if (!h.teleport(17.0, 9.0, 90) || !h.place_drone(0, 19.0, 9.0, -90)) return 45;
        if (!run(h, 20.0, FpsPlayInput{})) return 46;
        if (h.deaths() == 0) return 47;
        if (h.cores() != 1) return 48;
    }
    // Complete the level: three cores, then the exit.
    {
        FpsPlay h;
        if (!h.teleport(h.exit().x, h.exit().z, 0) || !run(h, 0.1, FpsPlayInput{}) || h.won()) return 49;
        for (const auto& item : std::vector<FpsPlay::Item>(h.items())) {
            if (item.kind != FpsPlay::ItemKind::Core) continue;
            if (!h.teleport(item.x, item.z, 0) || !run(h, 0.04, FpsPlayInput{})) return 50;
        }
        if (h.cores() != 3) return 51;
        if (!h.teleport(h.exit().x, h.exit().z, 0) || !run(h, 0.04, FpsPlayInput{}) || !h.won()) return 52;
        if (!h.reset() || h.won() || h.cores() != 0) return 53;
    }
    // Bad time and teleports into walls are refused.
    if (g.update(-1, FpsPlayInput{}) || g.update(std::nan(""), FpsPlayInput{})) return 54;
    if (g.teleport(1.0, 1.0, 0)) return 55;
    std::puts("fps_play_test passed");
    return 0;
}
