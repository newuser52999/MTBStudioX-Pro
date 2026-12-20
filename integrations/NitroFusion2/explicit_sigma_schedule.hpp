// Copyright 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
// Static flow-match schedule conversion, not a model implementation.
// Reference: Hugging Face Diffusers FlowMatchEulerDiscreteScheduler with the
// Z-Image-Turbo fixed-shift, non-inverted, non-alternative sigma configuration.
#pragma once

#include "schedule.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace mtb::nitrofusion2 {

struct ExplicitSigmaSchedule {
    std::uint32_t step_count{};
    // Active entries: step_count + 1, including the terminal zero.
    std::array<float, 5> sigmas{};
    std::array<double, 4> dedistill_scale{};
    bool requires_stepwise_lora{};
};

namespace detail {
[[nodiscard]] constexpr bool same_schedule(const Schedule& a,
                                          const Schedule& b) noexcept {
    if (a.step_count != b.step_count ||
        a.scheduler_shift != b.scheduler_shift ||
        a.classifier_free_guidance != b.classifier_free_guidance) {
        return false;
    }
    for (std::size_t i = 0; i < a.steps.size(); ++i) {
        if (a.steps[i].raw_sigma != b.steps[i].raw_sigma ||
            a.steps[i].dedistill_scale != b.steps[i].dedistill_scale) {
            return false;
        }
    }
    return true;
}
} // namespace detail

// Only canonical plans from make_schedule are accepted: reject modified
// (including already shifted) data instead of shifting it twice. Do not use for
// dynamic shifting, alternate schedulers, or other diffusion model families.
[[nodiscard]] constexpr std::optional<ExplicitSigmaSchedule>
make_explicit_sigma_schedule(const Schedule& input) noexcept {
    const auto plain = make_schedule(input.step_count, false);
    const auto with_lora = make_schedule(input.step_count, true);
    if (!plain || !with_lora ||
        (!detail::same_schedule(input, *plain) &&
         !detail::same_schedule(input, *with_lora))) {
        return std::nullopt;
    }

    ExplicitSigmaSchedule out{};
    out.step_count = input.step_count;
    const auto shift = static_cast<float>(input.scheduler_shift);
    for (std::uint32_t i = 0; i < input.step_count; ++i) {
        const auto raw = static_cast<float>(input.steps[i].raw_sigma);
        // Static flow-match rational time transform; output is already shifted.
        out.sigmas[i] = (shift * raw) / (1.0f + (shift - 1.0f) * raw);
        out.dedistill_scale[i] = input.steps[i].dedistill_scale;
        out.requires_stepwise_lora |= out.dedistill_scale[i] != 0.0;
    }
    // Out is value-initialized; zero at step_count is the terminal sigma.
    return out;
}

} // namespace mtb::nitrofusion2
