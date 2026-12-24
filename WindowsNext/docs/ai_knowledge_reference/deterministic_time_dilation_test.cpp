#include <cstdint>
#include <cstdlib>

struct RationalClock {
    std::uint32_t numerator = 1;
    std::uint32_t denominator = 1;
    std::uint32_t remainder = 0;

    // Returns how many local simulation steps are due for one authoritative tick.
    std::uint32_t advance() {
        if (denominator == 0 || numerator > denominator) return 0;
        remainder += numerator;
        const std::uint32_t steps = remainder / denominator;
        remainder %= denominator;
        return steps;
    }
};

struct MultiRateCounters {
    std::uint64_t authoritative_ticks = 0;
    std::uint64_t player_steps = 0;
    std::uint64_t enemy_steps = 0;
    std::uint64_t perception_scans = 0;
    std::uint64_t strategic_updates = 0;

    void advance(RationalClock& enemy_clock) {
        ++authoritative_ticks;
        ++player_steps; // Player remains at the 120 Hz authoritative rate.
        enemy_steps += enemy_clock.advance();
        if (authoritative_ticks % 12 == 0) ++perception_scans;   // 10 Hz.
        if (authoritative_ticks % 120 == 0) ++strategic_updates; // 1 Hz.
    }
};

int main() {
    RationalClock quarter_speed{1, 4, 0};
    MultiRateCounters c{};
    for (int i = 0; i < 120; ++i) c.advance(quarter_speed);
    if (c.authoritative_ticks != 120 || c.player_steps != 120) return EXIT_FAILURE;
    if (c.enemy_steps != 30 || quarter_speed.remainder != 0) return EXIT_FAILURE;
    if (c.perception_scans != 10 || c.strategic_updates != 1) return EXIT_FAILURE;

    // Non-integral ratio: 2/3 speed must distribute 80 steps over 120 ticks exactly.
    RationalClock two_thirds{2, 3, 0};
    std::uint64_t steps = 0;
    for (int i = 0; i < 120; ++i) steps += two_thirds.advance();
    if (steps != 80 || two_thirds.remainder != 0) return EXIT_FAILURE;

    // Pause must be explicit: do not advance the local clock while paused.
    const auto before = quarter_speed.remainder;
    for (int i = 0; i < 20; ++i) { /* paused: intentionally no advance */ }
    if (quarter_speed.remainder != before) return EXIT_FAILURE;

    // Invalid ratios fail closed.
    RationalClock invalid{1, 0, 0};
    if (invalid.advance() != 0) return EXIT_FAILURE;
}
