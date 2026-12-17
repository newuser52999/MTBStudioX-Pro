#pragma once

#include <cmath>
#include <cstdint>
#include <optional>

namespace mtb::dx12 {

// DXGI budget and usage are per segment and process. Unknown or stale data
// must never be interpreted as a zero-pressure sample.
enum class BudgetFreshness : std::uint8_t { Unavailable, Stale, Live };

struct MemoryBudgetSample {
    std::uint64_t budget_bytes{};
    std::uint64_t usage_bytes{};
    BudgetFreshness freshness{BudgetFreshness::Unavailable};
};

struct MemorySegmentPressure {
    std::optional<double> ratio;
    std::optional<bool> over_budget;
};

[[nodiscard]] inline MemorySegmentPressure evaluate_segment_pressure(
    const MemoryBudgetSample& sample) noexcept {
    if (sample.freshness != BudgetFreshness::Live || sample.budget_bytes == 0)
        return {};
    return {static_cast<double>(sample.usage_bytes) /
                static_cast<double>(sample.budget_bytes),
            sample.usage_bytes > sample.budget_bytes};
}

struct MemoryPressureReading {
    std::uint64_t sequence{}; // monotonically increasing, newly collected samples
    MemoryBudgetSample local;
    MemoryBudgetSample nonlocal;
    bool uma{};
};

struct GpuMemoryPressure {
    MemorySegmentPressure local;
    MemorySegmentPressure nonlocal;
    std::optional<double> effective_ratio;
};

[[nodiscard]] inline GpuMemoryPressure evaluate_memory_pressure(
    const MemoryPressureReading& reading) noexcept {
    GpuMemoryPressure result{evaluate_segment_pressure(reading.local),
                             evaluate_segment_pressure(reading.nonlocal), {}};
    // On UMA, nonlocal bytes need not represent a second usable pool.
    // Do not sum budgets or usage. On discrete GPUs, use the worst valid
    // pressure; require a live local reading before treating any reading as low.
    if (result.local.ratio) result.effective_ratio = result.local.ratio;
    if (!reading.uma && result.nonlocal.ratio &&
        (!result.effective_ratio || *result.nonlocal.ratio > *result.effective_ratio))
        result.effective_ratio = result.nonlocal.ratio;
    return result;
}

struct PressurePolicy {
    double downgrade_threshold{0.85};
    double upgrade_threshold{0.60};
    std::uint32_t downgrade_samples{3};
    std::uint32_t upgrade_samples{12};

    [[nodiscard]] bool valid() const noexcept {
        return std::isfinite(downgrade_threshold) && std::isfinite(upgrade_threshold) &&
               upgrade_threshold >= 0.0 && upgrade_threshold < downgrade_threshold &&
               downgrade_threshold <= 1.0 && downgrade_samples > 0 && upgrade_samples > 0;
    }
};

enum class PressureDecision : std::uint8_t { Hold, ReduceQuality, RecoverQuality };

class MemoryPressureController {
public:
    explicit MemoryPressureController(PressurePolicy policy = {}) noexcept : policy_(policy) {}

    void reset() noexcept {
        last_sequence_.reset();
        high_ = low_ = 0;
    }

    [[nodiscard]] PressureDecision observe(const MemoryPressureReading& reading) noexcept {
        if (!policy_.valid()) return PressureDecision::Hold;
        if (last_sequence_ && reading.sequence <= *last_sequence_)
            return PressureDecision::Hold;
        last_sequence_ = reading.sequence;
        const auto pressure = evaluate_memory_pressure(reading);
        if (!pressure.effective_ratio) {
            high_ = low_ = 0;
            return PressureDecision::Hold;
        }
        const double value = *pressure.effective_ratio;
        if (value >= policy_.downgrade_threshold) {
            low_ = 0;
            if (++high_ >= policy_.downgrade_samples) {
                high_ = 0;
                return PressureDecision::ReduceQuality;
            }
        } else if (pressure.local.ratio && value <= policy_.upgrade_threshold) {
            high_ = 0;
            if (++low_ >= policy_.upgrade_samples) {
                low_ = 0;
                return PressureDecision::RecoverQuality;
            }
        } else {
            high_ = low_ = 0;
        }
        return PressureDecision::Hold;
    }

private:
    PressurePolicy policy_;
    std::optional<std::uint64_t> last_sequence_;
    std::uint32_t high_{};
    std::uint32_t low_{};
};

} // namespace mtb::dx12
