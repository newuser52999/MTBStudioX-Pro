#include "../Source/Core/mtb_gpu_memory_pressure.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
using namespace mtb::dx12;

void require(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

MemoryBudgetSample live(std::uint64_t budget, std::uint64_t usage) {
    return {budget, usage, BudgetFreshness::Live};
}

void test_segments() {
    require(!evaluate_segment_pressure({}).ratio, "missing sample");
    require(!evaluate_segment_pressure(live(0, 100)).ratio, "zero budget");
    require(!evaluate_segment_pressure({100, 95, BudgetFreshness::Stale}).ratio, "stale sample");
    for (const auto usage : {0ULL, 70ULL, 85ULL, 95ULL, 100ULL, 110ULL}) {
        const auto pressure = evaluate_segment_pressure(live(100, usage));
        require(pressure.ratio && std::abs(*pressure.ratio - static_cast<double>(usage) / 100.0) < 1e-12,
                "pressure value");
        require(pressure.over_budget && *pressure.over_budget == (usage > 100ULL), "budget boundary");
    }
    constexpr auto largest = std::numeric_limits<std::uint64_t>::max();
    const auto near_max = evaluate_segment_pressure(live(largest - 1, largest));
    require(near_max.ratio && std::isfinite(*near_max.ratio) &&
            near_max.over_budget.value_or(false), "integer boundary does not depend on rounded ratio");
}

void test_segments_independent() {
    MemoryPressureReading reading{1, live(100, 70), live(100, 95), false};
    const auto discrete = evaluate_memory_pressure(reading);
    require(discrete.effective_ratio == discrete.nonlocal.ratio, "discrete worst valid segment");
    reading.uma = true;
    const auto uma = evaluate_memory_pressure(reading);
    require(uma.effective_ratio == uma.local.ratio, "UMA not double counted");
    reading.local.freshness = BudgetFreshness::Stale;
    require(!evaluate_memory_pressure(reading).effective_ratio, "UMA stale local is unknown");
    reading.uma = false;
    const auto partial = evaluate_memory_pressure(reading);
    require(!partial.local.ratio && partial.nonlocal.ratio &&
            partial.effective_ratio == partial.nonlocal.ratio, "independent partial query");
}

void test_dwell() {
    MemoryPressureController controller({0.85, 0.60, 3, 2});
    MemoryPressureReading reading{1, live(100, 85), {}, true};
    require(controller.observe(reading) == PressureDecision::Hold, "high 1");
    require(controller.observe(reading) == PressureDecision::Hold, "duplicate sequence");
    reading.sequence = 2;
    require(controller.observe(reading) == PressureDecision::Hold, "high 2");
    reading.sequence = 3;
    require(controller.observe(reading) == PressureDecision::ReduceQuality, "high 3");
    reading.local = live(100, 60);
    reading.sequence = 4;
    require(controller.observe(reading) == PressureDecision::Hold, "low 1");
    reading.sequence = 5;
    require(controller.observe(reading) == PressureDecision::RecoverQuality, "low 2");
    reading.sequence = 6;
    require(controller.observe(reading) == PressureDecision::Hold, "low 1 again");
    reading.sequence = 7;
    reading.local.freshness = BudgetFreshness::Stale;
    require(controller.observe(reading) == PressureDecision::Hold, "stale breaks dwell");
    reading.sequence = 8;
    reading.local = live(100, 60);
    require(controller.observe(reading) == PressureDecision::Hold, "low dwell freshly started");
    reading.sequence = 7;
    require(controller.observe(reading) == PressureDecision::Hold, "out of order");
    reading.sequence = 9;
    reading.local = live(100, 65);
    require(controller.observe(reading) == PressureDecision::Hold, "middle resets dwell");
    reading.sequence = 10;
    reading.local = live(100, 60);
    require(controller.observe(reading) == PressureDecision::Hold, "low 1 after middle");
    reading.sequence = 11;
    require(controller.observe(reading) == PressureDecision::RecoverQuality, "low 2 after middle");
    controller.reset();
    reading = {1, {}, live(100, 25), false};
    for (std::uint64_t i = 1; i <= 100; ++i) {
        reading.sequence = i;
        require(controller.observe(reading) == PressureDecision::Hold, "unknown local cannot upgrade");
    }
    MemoryPressureController invalid({0.6, 0.85, 1, 1});
    require(invalid.observe({0, live(100, 100), {}, true}) == PressureDecision::Hold,
            "invalid thresholds fail closed");
}
}

int main() {
    test_segments();
    test_segments_independent();
    test_dwell();
    std::cout << "GPU memory pressure policy regression passed\n";
}
