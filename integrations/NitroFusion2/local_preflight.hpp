// Copyright 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
#pragma once

#include "schedule.hpp"
#include "../HybridAI/provider_selector.hpp"
#include "../../WindowsNext/Source/Core/image_budget.hpp"

#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace mtb::nitrofusion2 {

struct LocalRequest {
    // Identity supplied by the existing trusted artifact owner, not a pathname.
    std::string_view bundle_id{};
    unsigned width{};
    unsigned height{};
    std::uint32_t steps{};
    bool dedistill{};
};

struct LocalProfile {
    LocalRequest request{};
    ai::Provider provider{ai::Provider::None};
    bool runtime_ready{};
    bool bundle_verified{}; // all model roles and licenses verified by caller
    bool peak_validated{};   // conservative simultaneous, incremental bound
    std::uint64_t peak_cpu_bytes{};
    std::uint64_t peak_gpu_bytes{};
};

struct LocalAdmission {
    ai::Provider provider{ai::Provider::None};
    Schedule schedule{};
    std::uint64_t peak_cpu_bytes{};
    std::uint64_t peak_gpu_bytes{};
};

// Policy only: no reservation, eviction, allocation, probing or inference.
// Use the existing MtbUmaMemoryManager under the SAME owner serialization.
// The template allows this header to be reviewed on branches preceding the
// ledger reconciliation without inventing a substitute memory-manager type.
template<class UmaLedger>
[[nodiscard]] std::optional<LocalAdmission> preflight_local(
    const UmaLedger& ledger, const LocalRequest& request,
    const LocalProfile& gpu, const LocalProfile& cpu) {
    const auto plan = make_schedule(request.steps, request.dedistill);
    const auto output = mtb::image_bytes(request.width, request.height);
    if (!plan || !output || request.bundle_id.empty() ||
        !ledger.is_initialized()) {
        return std::nullopt;
    }
    const auto& budget = ledger.budget();
    const auto& used = ledger.telemetry();
    // Default reference/estimated UMA data does not authorize real inference.
    if (!budget.valid || budget.physical_estimated || !budget.os_available_known) {
        return std::nullopt;
    }
    const auto available = ledger.available_budget_bytes();
    const auto eligible = [&](const LocalProfile& profile, ai::Provider lane) {
        const auto& r = profile.request;
        if (profile.provider != lane || !profile.runtime_ready ||
            !profile.bundle_verified || !profile.peak_validated ||
            r.bundle_id != request.bundle_id || r.width != request.width ||
            r.height != request.height || r.steps != request.steps ||
            r.dedistill != request.dedistill ||
            profile.peak_cpu_bytes < output ||
            profile.peak_cpu_bytes > available ||
            profile.peak_gpu_bytes > available - profile.peak_cpu_bytes) {
            return false;
        }
        if (lane == ai::Provider::LocalCpu) {
            return profile.peak_gpu_bytes == 0;
        }
        return profile.peak_gpu_bytes != 0 && budget.live_gpu_budget &&
            used.gpu_allocated_bytes <= budget.effective_gpu_cap_bytes &&
            profile.peak_gpu_bytes <=
                budget.effective_gpu_cap_bytes - used.gpu_allocated_bytes;
    };

    const bool gpu_ok = eligible(gpu, ai::Provider::LocalGpu);
    const bool cpu_ok = eligible(cpu, ai::Provider::LocalCpu);
    // Existing selector owns routing; NPU and online providers are deliberately
    // not offered as no NitroFusion2 runtime has been verified for them.
    const std::vector<ai::Capability> offered{
        {ai::Provider::LocalGpu, gpu_ok, gpu_ok, gpu_ok},
        {ai::Provider::LocalCpu, cpu_ok, cpu_ok, cpu_ok}
    };
    const auto selected = ai::select(offered);
    if (selected != ai::Provider::LocalGpu && selected != ai::Provider::LocalCpu) {
        return std::nullopt;
    }
    const auto& profile = selected == ai::Provider::LocalGpu ? gpu : cpu;
    return LocalAdmission{selected, *plan, profile.peak_cpu_bytes,
                          profile.peak_gpu_bytes};
}

} // namespace mtb::nitrofusion2
