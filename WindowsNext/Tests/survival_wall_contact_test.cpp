// Survival Horror scene-fallback collision: walking into a wall must never
// leave the player frozen against it. Before the fix, stopping at a wall
// could round the body an ulp into it (pose.x+(face-pose.x-width) > face);
// every later move on both axes then saw an overlap and was refused.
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

int main() {
    ControlPolicy modern; modern.select(ControlStyle::Modern);
    CameraPolicy camera;

    // 1. Seeded walks into a wall on each side: the body ends exactly at the
    //    face, never inside, and can then slide along the wall and walk away.
    {
        std::mt19937_64 rng(20261218);
        std::uniform_real_distribution<double> place(-50, 50), size(0.3, 3), gap(0.05, 3);
        const ControlInput toward[4] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        const ControlInput along[4] = {{0, 1}, {0, 1}, {1, 0}, {1, 0}};
        int frozen = 0, overlapped = 0, not_away = 0, runs = 0;
        for (int trial = 0; trial < 20000; ++trial) {
            const int side = trial % 4;
            const double w = size(rng), h = size(rng);
            CharacterPose p; p.x = place(rng); p.y = place(rng);
            Bounds wall;
            switch (side) {
            case 0: wall = {p.x + w + gap(rng), p.y - 40, 0.7, 80}; break;   // east
            case 1: wall = {p.x - gap(rng) - 0.7, p.y - 40, 0.7, 80}; break; // west
            case 2: wall = {p.x - 40, p.y + h + gap(rng), 80, 0.7}; break;   // north
            default: wall = {p.x - 40, p.y - gap(rng) - 0.7, 80, 0.7}; break; // south
            }
            const std::vector<Bounds> walls{wall};
            for (int i = 0; i < 60; ++i)
                if (!advance_with_collision(modern, camera, toward[side], 0.25, p, w, h, walls)) { ++frozen; break; }
            ++runs;
            if (inside(p, w, h, wall)) ++overlapped;
            const double ax = p.x, ay = p.y;
            advance_with_collision(modern, camera, along[side], 0.25, p, w, h, walls);
            if (p.x == ax && p.y == ay) ++frozen;
            const double bx = p.x, by = p.y;
            const ControlInput away{-toward[side].move_x, -toward[side].move_y};
            advance_with_collision(modern, camera, away, 0.25, p, w, h, walls);
            if (p.x == bx && p.y == by) ++not_away;
        }
        std::printf("walls: %d runs, %d inside, %d frozen, %d could not back off\n", runs, overlapped, frozen, not_away);
        CHECK(overlapped == 0, "a stop at a wall leaves the body outside it");
        CHECK(frozen == 0, "the player can slide along a wall they stopped at");
        CHECK(not_away == 0, "the player can walk away from a wall they stopped at");
    }

    // 2. A body grazing a face by less than the contact slack (an old save,
    //    another provider) still slides along it and walks away from it.
    {
        const std::vector<Bounds> walls{{1, -10, 0.5, 20}};
        CharacterPose p; p.x = 0.5 + 5e-8; p.y = 0;       // 5e-8 into the wall
        CHECK(advance_with_collision(modern, camera, {0, 1}, 0.25, p, 0.5, 0.5, walls) && p.y > 0,
              "a grazing body slides along the wall");
        const double x = p.x;
        CHECK(advance_with_collision(modern, camera, {1, 0}, 0.25, p, 0.5, 0.5, walls) && p.x <= x,
              "a grazing body does not go further in");
        CHECK(advance_with_collision(modern, camera, {-1, 0}, 0.25, p, 0.5, 0.5, walls) && p.x < x,
              "a grazing body walks away");
    }

    // 3. A body truly inside a solid can walk out the near side, never deeper.
    {
        const std::vector<Bounds> walls{{0, 0, 4, 4}};
        CharacterPose p; p.x = 0.2; p.y = 1.5;              // left part of the block
        const double x0 = p.x;
        CHECK(advance_with_collision(modern, camera, {1, 0}, 0.25, p, 0.5, 0.5, walls) && p.x == x0,
              "an embedded body cannot push toward the solid's middle");
        CHECK(advance_with_collision(modern, camera, {-1, 0}, 0.25, p, 0.5, 0.5, walls) && p.x < x0,
              "an embedded body can walk out the near side");
        for (int i = 0; i < 20; ++i) advance_with_collision(modern, camera, {-1, 0}, 0.25, p, 0.5, 0.5, walls);
        CHECK(!inside(p, 0.5, 0.5, walls[0]), "walking out ends outside the solid");
        const double y0 = p.y;
        CHECK(advance_with_collision(modern, camera, {0, 1}, 0.25, p, 0.5, 0.5, walls) && p.y > y0,
              "after walking out the body slides along the face");
    }

    // 4. Corners: walking diagonally into an inside corner stops on both faces
    //    exactly, and each way out still works.
    {
        std::mt19937_64 rng(77);
        std::uniform_real_distribution<double> place(-20, 20), size(0.3, 2), gap(0.05, 2);
        int bad = 0;
        for (int trial = 0; trial < 4000; ++trial) {
            const double w = size(rng), h = size(rng);
            CharacterPose p; p.x = place(rng); p.y = place(rng);
            const std::vector<Bounds> walls{{p.x + w + gap(rng), p.y - 30, 0.9, 60},
                                            {p.x - 30, p.y + h + gap(rng), 60, 0.9}};
            for (int i = 0; i < 60; ++i) advance_with_collision(modern, camera, {1, 1}, 0.25, p, w, h, walls);
            if (inside(p, w, h, walls[0]) || inside(p, w, h, walls[1])) ++bad;
            const double cx = p.x, cy = p.y;
            CharacterPose q = p;
            advance_with_collision(modern, camera, {-1, 0}, 0.25, q, w, h, walls);
            if (q.x >= cx) ++bad;
            q = p;
            advance_with_collision(modern, camera, {0, -1}, 0.25, q, w, h, walls);
            if (q.y >= cy) ++bad;
        }
        CHECK(bad == 0, "inside corners stop exactly and can be left");
    }

    // 5. The same through MotionProviders' scene fallback (the solver Survival
    //    Horror falls back to when the physics bridge fails).
    {
        MotionProviders providers;
        CHECK(providers.selected() == PhysicsProvider::SceneFallback, "fallback is the default provider");
        const std::vector<Bounds> walls{{3.3, -5, 0.7, 20}};
        CharacterPose p; p.x = 0.1;
        for (int i = 0; i < 40; ++i) providers.advance(modern, camera, {1, 0}, 0.1, p, 0.7, 0.7, walls);
        CHECK(p.x + 0.7 <= 3.3, "fallback stops at the face");
        const double y0 = p.y;
        CHECK(providers.advance(modern, camera, {0, 1}, 0.1, p, 0.7, 0.7, walls) && p.y > y0,
              "fallback slides along the wall");
    }

    // 6. Unchanged behaviour: free movement, thin walls are not tunnelled.
    {
        CharacterPose p;
        CHECK(advance_with_collision(modern, camera, {1, 0}, 0.25, p, 0.5, 0.5, {}) && p.x > 0, "free movement");
        const std::vector<Bounds> thin{{1, -5, 0.01, 10}};
        CharacterPose q;
        for (int i = 0; i < 40; ++i) advance_with_collision(modern, camera, {1, 0}, 0.25, q, 0.5, 0.5, thin);
        CHECK(q.x + 0.5 <= 1, "a thin wall still stops the player");
    }

    if (failures) { std::printf("%d failure(s)\n", failures); return 1; }
    std::printf("survival_wall_contact_test passed\n");
    return 0;
}
