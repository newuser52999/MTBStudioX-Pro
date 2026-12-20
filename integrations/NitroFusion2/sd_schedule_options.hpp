// Copyright 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
// Optional API adapter; requires the pinned stable-diffusion.cpp public header.
// No third-party implementation, model, loader, execution, or device selection.
#pragma once

#include "explicit_sigma_schedule.hpp"
#include <stable-diffusion.h>
#include <cstddef>
#include <memory>
#include <utility>

namespace mtb::nitrofusion2 {

enum class OptionsError { None, InvalidSchedule, StepwiseLoraUnsupported,
                          CreateFailed, SetterFailed };

struct OptionsDeleter {
    void operator()(sd_img_gen_opt_t* p) const noexcept { if (p) sd_opt_free(p); }
};
using ScheduleOptions = std::unique_ptr<sd_img_gen_opt_t, OptionsDeleter>;

struct OptionsResult {
    ScheduleOptions options{};
    OptionsError error{OptionsError::None};
    sd_status_t setter_status{SD_STATUS_OK};
};

// A fresh, caller-owned option handle is returned ONLY after every setter
// succeeds. The owner must still verify local readiness/model identity, set
// text/dimensions/seed, admit memory, and execute separately. Do not mutate
// these schedule fields or add a LoRA/other conditioning in the caller.
// This is the fixed, text-to-image, no-variable-adapter path only.
[[nodiscard]] inline OptionsResult make_sd_schedule_options(const Schedule& plan) {
    const auto explicit_plan = make_explicit_sigma_schedule(plan);
    if (!explicit_plan) return {{}, OptionsError::InvalidSchedule, SD_STATUS_OK};
    if (explicit_plan->requires_stepwise_lora) {
        return {{}, OptionsError::StepwiseLoraUnsupported, SD_STATUS_OK};
    }
    ScheduleOptions options{sd_img_gen_opt_create()};
    if (!options) return {{}, OptionsError::CreateFailed, SD_STATUS_OK};

    // Backend's explicit table bypasses its normal scheduler. No second shift.
    auto status = sd_opt_set_floats(options.get(), "sample.sigmas",
        explicit_plan->sigmas.data(), static_cast<std::size_t>(plan.step_count) + 1);
    if (status == SD_STATUS_OK)
        status = sd_opt_set_int(options.get(), "sample.steps", plan.step_count);
    if (status == SD_STATUS_OK)
        status = sd_opt_set_string(options.get(), "sample.method", "euler");
    if (status == SD_STATUS_OK)
        status = sd_opt_set_float(options.get(), "sample.guidance.txt_cfg", 1.0);
    if (status == SD_STATUS_OK)
        status = sd_opt_set_string(options.get(), "cache.mode", "disabled");
    if (status != SD_STATUS_OK)
        return {{}, OptionsError::SetterFailed, status}; // RAII frees incomplete handle.
    return {std::move(options), OptionsError::None, SD_STATUS_OK};
}

} // namespace mtb::nitrofusion2
