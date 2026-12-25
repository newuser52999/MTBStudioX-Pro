// Survival Horror scene-fallback collision: a body that is already inside
// solid ground (an old save, a start point placed in a wall, another motion
// provider) must be able to walk out, and never deeper. Before the fix the
// "away from the middle" rule looked at each solid alone: a body exactly at a
// block's middle, or on the seam between two tiles of one wall, was held by
// every solid in every direction and stayed frozen for good.
#include "../Source/Core/survival_collision.hpp"
#include "../Source/Core/survival_motion_providers.hpp"
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace mtb::survival;
using mtb::scene2d::Bounds;

static int failures = 0;
#define CHECK(cond, what) do { if (!(cond)) { std::printf("FAIL %s (line %d)\n", what, __LINE__); ++failures; } } while (0)

static bool inside(const CharacterPose& p, double w, double h, const Bounds& b) {
    return p.x < b.x + b.width && p.x + w > b.x && p.y < b.y + b.height && p.y + h > b.y;
}
static bool inside_any(const CharacterPose& p, double w, double h, const std::vector<Bounds>& s) {
    for (const auto& b : s) if (inside(p, w, h, b)) return true;
    return false;
}

static const double dirs[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}};

int main() {
    ControlPolicy modern; modern.select(ControlStyle::Modern);
    CameraPolicy camera;
    const double w = 0.5, h = 0.5;

    // Every direction moves, and walking it for a while ends outside.
    const auto all_ways_out = [&](const std::vector<Bounds>& solids, double x, double y, const char* what) {
        int moved = 0, out = 0;
        for (const auto& d : dirs) {
            CharacterPose p; p.x = x; p.y = y;
            if (advance_with_collision(modern, camera, {d[0], d[1]}, 0.25, p, w, h, solids) &&
                (p.x != x || p.y != y)) ++moved;
            for (int i = 0; i < 400; ++i) advance_with_collision(modern, camera, {d[0], d[1]}, 0.25, p, w, h, solids);
            if (!inside_any(p, w, h, solids)) ++out;
        }
        if (moved != 8 || out != 8) std::printf("%s: %d of 8 move, %d of 8 get out\n", what, moved, out);
        CHECK(moved == 8 && out == 8, what);
    };

    // 1. Exactly at the middle of one block.
    all_ways_out({{0, 0, 4, 4}}, 1.75, 1.75, "a body centred in a block can leave every way");

    // 2. On the corner where four tiles of one wall meet (also its middle).
    all_ways_out({{0, 0, 2, 2}, {2, 0, 2, 2}, {0, 2, 2, 2}, {2, 2, 2, 2}}, 1.75, 1.75,
                 "a body where four tiles meet can leave every way");

    // 3. Overlapping (not only touching) solids count as one too.
    all_ways_out({{0, 0, 2.5, 4}, {1.5, 0, 2.5, 4}}, 1.75, 1.75,
                 "a body centred in two overlapping blocks can leave every way");

    // 4. On the seam of a tiled wall but off its middle: the near side opens,
    //    the far side (deeper) stays shut. Old code froze both.
    {
        const std::vector<Bounds> wall{{0, 0, 1, 4}, {1, 0, 1, 4}, {2, 0, 1, 4}, {3, 0, 1, 4}};
        CharacterPose p; p.x = 0.75; p.y = 1.75;    // straddles tiles 0 and 1, left of the wall's middle
        const double x0 = p.x;
        CHECK(advance_with_collision(modern, camera, {-1, 0}, 0.25, p, w, h, wall) && p.x < x0,
              "a body on a tile seam walks out the near side");
        p.x = x0;
        CHECK(advance_with_collision(modern, camera, {1, 0}, 0.25, p, w, h, wall) && p.x == x0,
              "a body on a tile seam cannot push deeper into the wall");
        p.x = x0;
        for (int i = 0; i < 400; ++i) advance_with_collision(modern, camera, {-1, 0}, 0.25, p, w, h, wall);
        CHECK(!inside_any(p, w, h, wall), "walking out of a tiled wall ends outside it");
        CHECK(p.x + w <= 0, "the body left through the wall's outer face");
    }

    // 5. Unchanged: a small block touching a big wall. Inside the small block
    //    the way out is away from the big wall, not into it.
    {
        const std::vector<Bounds> s{{0, 0, 1, 4}, {1, 0, 40, 4}};
        CharacterPose p; p.x = 0.6; p.y = 1.0;
        const double x0 = p.x;
        CHECK(advance_with_collision(modern, camera, {1, 0}, 0.25, p, w, h, s) && p.x == x0,
              "inside a block touching a wall the body cannot walk into the wall");
        CHECK(advance_with_collision(modern, camera, {-1, 0}, 0.25, p, w, h, s) && p.x < x0,
              "inside a block touching a wall the body walks out the open side");
    }

    // 6. Unchanged: a solid that only lies ahead (not embedded) still stops the
    //    body flush with its face, even with other solids around it.
    {
        const std::vector<Bounds> s{{5, 0, 1, 4}, {6, 0, 1, 4}, {-10, 10, 30, 1}};
        CharacterPose p; p.x = 2; p.y = 1;
        for (int i = 0; i < 200; ++i) advance_with_collision(modern, camera, {1, 0}, 0.25, p, w, h, s);
        CHECK(p.x + w <= 5 && p.x + w > 5 - 1e-6, "walking into a tiled wall stops flush with its face");
        CHECK(!inside_any(p, w, h, s), "the stop is outside the wall");
    }

    // 7. Seeded: random tiled walls (touching or overlapping tiles, fractional
    //    sizes) with a body placed inside. No move ever goes deeper (the body's
    //    middle never moves toward the wall's middle on an axis where it is
    //    inside the wall), and the body can always get out along some axis
    //    direction. Old code: many placements were frozen in every direction.
    {
        std::mt19937_64 rng(20261225);
        std::uniform_real_distribution<double> unit(0, 1);
        int runs = 0, deeper = 0, trapped = 0;
        for (int run = 0; run < 1500; ++run) {
            const int tiles = 1 + static_cast<int>(unit(rng) * 5);
            const double tile_h = 1 + unit(rng) * 3, y0 = -5 + unit(rng) * 10;
            std::vector<Bounds> wall;
            double x = -5 + unit(rng) * 10;
            const double left = x;
            for (int t = 0; t < tiles; ++t) {
                const double tw = 0.6 + unit(rng) * 2;
                wall.push_back({x, y0, tw, tile_h});
                x += unit(rng) < 0.3 ? tw * (0.5 + unit(rng) * 0.5) : tw;   // overlap sometimes
            }
            double right = left;
            for (const auto& b : wall) right = (std::max)(right, b.x + b.width);
            const double bw = 0.2 + unit(rng) * 0.4, bh = 0.2 + unit(rng) * (tile_h - 0.3);
            CharacterPose start;
            start.x = left + unit(rng) * (right - left - bw);
            start.y = y0 + unit(rng) * (tile_h - bh);
            if (unit(rng) < 0.25) start.x = left + (right - left) / 2 - bw / 2;   // exactly centred
            if (!inside_any(start, bw, bh, wall)) continue;
            ++runs;
            const double mid_x = left + (right - left) / 2, mid_y = y0 + tile_h / 2;
            int escapes = 0;
            for (const auto& d : dirs) {
                CharacterPose p = start;
                const double before_x = std::fabs(p.x + bw / 2 - mid_x), before_y = std::fabs(p.y + bh / 2 - mid_y);
                if (!advance_with_collision(modern, camera, {d[0], d[1]}, 0.25, p, bw, bh, wall)) { ++deeper; continue; }
                // Toward the middle while still inside is deeper. Sliding
                // along the outer face after stepping out is not.
                if (inside_any(p, bw, bh, wall) &&
                    (std::fabs(p.x + bw / 2 - mid_x) < before_x - 1e-9 ||
                     std::fabs(p.y + bh / 2 - mid_y) < before_y - 1e-9)) ++deeper;
                if (d[0] == 0 || d[1] == 0) {
                    for (int i = 0; i < 400; ++i) advance_with_collision(modern, camera, {d[0], d[1]}, 0.25, p, bw, bh, wall);
                    if (!inside_any(p, bw, bh, wall)) ++escapes;
                }
            }
            if (escapes < 2) ++trapped;   // at least out along x one way and along y one way
        }
        std::printf("embedded: %d runs, %d moves deeper, %d trapped\n", runs, deeper, trapped);
        CHECK(runs > 1000, "enough embedded placements");
        CHECK(deeper == 0, "no move takes an embedded body deeper into a wall");
        CHECK(trapped == 0, "every embedded body can walk out");
    }

    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("survival embedded escape: all passed\n");
    return 0;
}
