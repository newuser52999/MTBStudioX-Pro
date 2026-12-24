#include <algorithm>
#include <cmath>
#include <cstdlib>

struct HealthState { double hp; double recoverable_max; double floor; };
struct HitResult { double shield_left; double hp_damage; double hp_left; };

static HitResult apply_shielded_hit(double shield, double hp, double damage) {
    shield = std::max(0.0, shield);
    hp = std::max(0.0, hp);
    damage = std::max(0.0, damage);
    const double absorbed = std::min(shield, damage);
    const double overflow = damage - absorbed;
    const double hp_damage = std::min(hp, overflow);
    return {shield - absorbed, hp_damage, hp - hp_damage};
}

static HealthState apply_loss_gauge_hit(HealthState s, double damage, double alpha) {
    s.floor = std::clamp(s.floor, 0.0, std::max(0.0, s.recoverable_max));
    s.recoverable_max = std::max(s.floor, s.recoverable_max - alpha * std::max(0.0, damage));
    s.hp = std::min(s.recoverable_max, std::max(0.0, s.hp - std::max(0.0, damage)));
    return s;
}

static bool near(double a, double b) { return std::abs(a - b) < 1e-9; }

int main() {
    auto a = apply_shielded_hit(100.0, 500.0, 80.0);
    if (!near(a.shield_left, 20.0) || !near(a.hp_damage, 0.0) || !near(a.hp_left, 500.0)) return EXIT_FAILURE;
    auto b = apply_shielded_hit(40.0, 500.0, 100.0);
    if (!near(b.shield_left, 0.0) || !near(b.hp_damage, 60.0) || !near(b.hp_left, 440.0)) return EXIT_FAILURE;
    auto c = apply_shielded_hit(0.0, 30.0, 100.0);
    if (!near(c.hp_damage, 30.0) || !near(c.hp_left, 0.0)) return EXIT_FAILURE;
    auto d = apply_shielded_hit(10.0, 30.0, -5.0);
    if (!near(d.shield_left, 10.0) || !near(d.hp_left, 30.0)) return EXIT_FAILURE;

    auto e = apply_loss_gauge_hit({2400.0, 2400.0, 600.0}, 420.0, 0.35);
    if (!near(e.recoverable_max, 2253.0) || !near(e.hp, 1980.0)) return EXIT_FAILURE;
    auto f = apply_loss_gauge_hit({650.0, 700.0, 600.0}, 500.0, 0.35);
    if (!near(f.recoverable_max, 600.0) || !near(f.hp, 150.0)) return EXIT_FAILURE;
    auto g = apply_loss_gauge_hit({100.0, 100.0, 50.0}, -20.0, 0.35);
    if (!near(g.recoverable_max, 100.0) || !near(g.hp, 100.0)) return EXIT_FAILURE;
    auto h = apply_loss_gauge_hit({100.0, 100.0, 50.0}, 1000.0, 0.35);
    if (!near(h.recoverable_max, 50.0) || !near(h.hp, 0.0)) return EXIT_FAILURE;
}
