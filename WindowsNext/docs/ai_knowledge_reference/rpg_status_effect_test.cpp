#include <algorithm>
#include <cstdint>
#include <cstdlib>

struct TimedEffect { std::uint32_t remaining_ticks = 0; std::int32_t magnitude_milli = 0; };

static void apply_or_refresh(TimedEffect& e, std::uint32_t duration, std::int32_t magnitude) {
    // Stronger reapplication wins; equal/weaker application cannot shorten duration.
    if (magnitude > e.magnitude_milli) {
        e.magnitude_milli = magnitude;
        e.remaining_ticks = duration;
    } else if (magnitude == e.magnitude_milli) {
        e.remaining_ticks = std::max(e.remaining_ticks, duration);
    }
}

static void step(TimedEffect& e) {
    if (e.remaining_ticks > 0 && --e.remaining_ticks == 0) e.magnitude_milli = 0;
}
static bool active(const TimedEffect& e) { return e.remaining_ticks != 0; }

int main() {
    TimedEffect poison{};
    apply_or_refresh(poison, 120, 250);
    if (!active(poison) || poison.magnitude_milli != 250) return EXIT_FAILURE;
    for (int i = 0; i < 60; ++i) step(poison);
    if (poison.remaining_ticks != 60) return EXIT_FAILURE;
    apply_or_refresh(poison, 30, 100);
    if (poison.remaining_ticks != 60 || poison.magnitude_milli != 250) return EXIT_FAILURE;
    apply_or_refresh(poison, 90, 250);
    if (poison.remaining_ticks != 90) return EXIT_FAILURE;
    apply_or_refresh(poison, 45, 400);
    if (poison.remaining_ticks != 45 || poison.magnitude_milli != 400) return EXIT_FAILURE;
    for (int i = 0; i < 45; ++i) step(poison);
    if (active(poison) || poison.magnitude_milli != 0) return EXIT_FAILURE;
    step(poison);
    if (poison.remaining_ticks != 0) return EXIT_FAILURE;
}
