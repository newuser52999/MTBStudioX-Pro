#include "../Source/Core/game_formulas.hpp"
#include <cstdio>

using namespace mtb::formulas;

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)
static bool near(double a, double b, double e = 1e-6) { return std::abs(a - b) <= e; }

int main() {
    const auto j = jump_from_apex(2.0, 0.5);
    CHECK(near(j.gravity, 16) && near(j.speed, 8));
    CHECK(near(j.speed * 0.5 - 0.5 * j.gravity * 0.25, 2.0));
    CHECK(jump_from_apex(0, 1).speed == 0);

    // One 0.2 s step equals twenty 0.01 s steps.
    double a = damp(0, 10, 5, 0.2), b = 0;
    for (int i = 0; i < 20; ++i) b = damp(b, 10, 5, 0.01);
    CHECK(near(a, b));
    Spring one, many;
    spring_step(one, 1, 8, 0.2);
    for (int i = 0; i < 20; ++i) spring_step(many, 1, 8, 0.01);
    CHECK(near(one.position, many.position) && near(one.velocity, many.velocity));
    CHECK(one.position > 0 && one.position < 1);

    double t = 0;
    CHECK(intercept_time({10, 0, 0}, {0, 5, 0}, 13, t) && near(t, 10.0 / 12.0));
    CHECK(intercept_time({10, 0, 0}, {-5, 0, 0}, 5, t) && near(t, 1));
    CHECK(!intercept_time({10, 0, 0}, {20, 0, 0}, 5, t));

    CHECK(tyre_force(0, 3000) == 0);
    CHECK(near(tyre_force(0.1, 3000), -tyre_force(-0.1, 3000)));
    CHECK(std::abs(tyre_force(0.1, 3000)) <= 3000);

    // Equal masses, elastic, head on: velocities swap.
    const double impulse = collision_impulse(-2, 1, 1, 1);
    CHECK(near(1 - impulse, -1));
    CHECK(collision_impulse(2, 1, 1, 1) == 0);

    TwoBone ik;
    CHECK(two_bone_ik(1, 1, 2, ik) && near(ik.elbow, pi) && near(ik.shoulder_offset, 0));
    CHECK(two_bone_ik(3, 4, 5, ik) && near(ik.elbow, pi / 2));
    CHECK(!two_bone_ik(0, 1, 1, ik));

    double enter = 0, u = 0, v = 0;
    CHECK(ray_box({-5, 0, 0}, {1, 0, 0}, {-1, -1, -1}, {1, 1, 1}, enter) && near(enter, 4));
    CHECK(!ray_box({-5, 3, 0}, {1, 0, 0}, {-1, -1, -1}, {1, 1, 1}, enter));
    CHECK(ray_triangle({0.25, 0.25, 1}, {0, 0, -1}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, t, u, v));
    CHECK(near(t, 1) && near(u, 0.25) && near(v, 0.25));
    CHECK(!ray_triangle({2, 2, 1}, {0, 0, -1}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, t, u, v));

    CHECK(near(fresnel_schlick(1, 0.04), 0.04) && near(fresnel_schlick(0, 0.04), 1));
    CHECK(near(ggx_distribution(1, 1), 1 / pi) && ggx_distribution(0, 0.5) == 0);
    CHECK(near(power_heuristic(0.3, 0.7) + power_heuristic(0.7, 0.3), 1));

    Reservoir r;
    r.add(7, 1, 0.5);
    r.add(8, 0, 0.0);
    r.add(9, 3, 0.5);
    CHECK(r.sample == 9 && r.count == 3 && near(r.weight_sum, 4));

    CHECK(value_noise(3.5, -2.25, 1) == value_noise(3.5, -2.25, 1));
    for (int i = -50; i < 50; ++i) {
        const double h = fbm(i * 0.37, i * -0.91, 42);
        CHECK(h >= 0 && h <= 1);
    }

    if (!failures) std::printf("game formulas: all checks passed\n");
    return failures ? 1 : 0;
}
