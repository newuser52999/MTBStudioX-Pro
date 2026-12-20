// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 The NitroFusion2 Authors.
// Modifications: Copyright 2026 MTBSTUDIOX — MTBSTUDIOX PRO.
// Adapted from inference.py at c3f6979e7e595ccd1e8c8bde7e546be0df1a575e.
// Changes: translate the schedule to C++20, bound step count and represent
// adapter weights explicitly for an optional external inference provider.
#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace mtb::nitrofusion2 {

struct Step {
    double raw_sigma{};
    double dedistill_scale{};
};

struct Schedule {
    std::uint32_t step_count{};
    double scheduler_shift{};
    std::array<Step, 4> steps{};
    double classifier_free_guidance{}; // Diffusers guidance_scale, not ComfyUI CFG.
};

// No model loading, device selection, downloads or allocation.
// raw_sigma is scheduler input, NOT a pre-shifted sigma.
// Pass adapter_available=true only after the matching LoRA is loaded.
[[nodiscard]] constexpr std::optional<Schedule> make_schedule(
    std::uint32_t count, bool adapter_available) noexcept {
    constexpr std::array<double, 4> shifts{3.0, 6.0, 8.0, 9.0};
    constexpr std::array<std::array<double, 4>, 4> scales{{
        {0.0, 0.0, 0.0, 0.0},
        {0.5, 0.0, 0.0, 0.0},
        {0.5, 0.6, 0.0, 0.0},
        {0.5, 0.6, 0.7, 0.0}
    }};
    if (count == 0 || count > shifts.size()) {
        return std::nullopt;
    }

    Schedule result{};
    result.step_count = count;
    result.scheduler_shift = shifts[count - 1];
    for (std::uint32_t i = 0; i < count; ++i) {
        result.steps[i] = {
            1.0 - static_cast<double>(i) / static_cast<double>(count),
            adapter_available ? scales[count - 1][i] : 0.0
        };
    }
    return result;
}

} // namespace mtb::nitrofusion2
