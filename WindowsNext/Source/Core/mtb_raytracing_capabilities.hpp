#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mtb {

enum class RtVendor : std::uint8_t {
    Unknown = 0,
    Amd,
    Nvidia,
    Intel
};

enum class AmdRtArch : std::uint8_t {
    None = 0,
    Rdna2,
    Rdna3,
    Rdna35Apu,
    Rdna4
};

enum class RtTier : std::uint8_t {
    Disabled = 0,
    HybridShadowsAo,
    FullRayTracing,
    PathTracing
};

enum class RtBackend : std::uint8_t {
    None = 0,
    Dxr11,
    Dxr12ClasPtlas,
    VulkanRt,
    VulkanMlas,
    HipRt32
};

struct RtHardwareProfile {
    RtVendor vendor = RtVendor::Unknown;
    AmdRtArch amd_arch = AmdRtArch::None;
    bool is_integrated = false;
    bool hw_raytracing_supported = false;
    bool fp16_ml_denoiser_supported = false;
    bool hip_rt_32_available = false;
    bool dxr_supported = false;
    bool dxr_clas_ptlas_supported = false;
    bool vulkan_rt_supported = false;
    bool vk_amdx_mlas_supported = false;
    std::uint32_t dedicated_vram_mb = 0;
    std::uint32_t system_ram_mb = 0;
    float target_render_scale = 1.0f;
    // True only after a successful SDK/driver/platform capability query.
    bool fsr_ray_regeneration_supported = false;
    bool fsr_radiance_caching_supported = false;
    bool bvh_compaction_supported = false;
    // Total budget for this RT workload, not extra memory to add to UMA.
    bool has_live_rt_budget = false;
    std::uint32_t live_rt_budget_mb = 0;
};

struct RtOverrides {
    bool force_tier = false;
    RtTier forced_tier = RtTier::Disabled;
    bool allow_ray_regeneration = true;
    bool allow_radiance_caching = true;
};

struct RtRecommendation {
    RtTier tier = RtTier::Disabled;
    RtBackend primary_backend = RtBackend::None;
    bool enable_fsr_ray_regeneration = false;
    bool enable_fsr_radiance_caching = false;
    bool enable_bvh_compaction = false;
    bool use_mlas_or_clas = false;
    std::uint32_t effective_rt_vram_budget_mb = 0;
    float recommended_ray_scale = 0.0f;
    float final_render_scale = 1.0f;
    // Availability for a separate compute/offline path, not active rendering.
    bool offline_hip_rt_available = false;
};

[[nodiscard]] constexpr bool is_valid_rt_tier(RtTier tier) noexcept {
    return static_cast<std::uint8_t>(tier) <= static_cast<std::uint8_t>(RtTier::PathTracing);
}

[[nodiscard]] constexpr std::uint32_t compute_effective_rt_vram_mb(const RtHardwareProfile& hw) noexcept {
    if (!hw.is_integrated) {
        return hw.has_live_rt_budget
            ? std::min(hw.dedicated_vram_mb, hw.live_rt_budget_mb)
            : hw.dedicated_vram_mb;
    }
    // Conservative 25% policy ceiling, not a claim about available VRAM.
    const std::uint32_t safe_uma_cap = hw.system_ram_mb / 4u;
    if (hw.has_live_rt_budget) {
        return std::min(safe_uma_cap, hw.live_rt_budget_mb);
    }
    if (hw.dedicated_vram_mb > 0u) {
        return std::min(hw.dedicated_vram_mb, safe_uma_cap);
    }
    return safe_uma_cap;
}

[[nodiscard]] inline RtRecommendation evaluate_raytracing_plan(
    const RtHardwareProfile& hw,
    const RtOverrides& overrides = {}) noexcept {

    RtRecommendation out{};

    const float valid_scale = (std::isfinite(hw.target_render_scale) && hw.target_render_scale > 0.0f)
        ? std::clamp(hw.target_render_scale, 0.25f, 2.0f)
        : 1.0f;

    out.final_render_scale = valid_scale;
    out.offline_hip_rt_available = hw.hip_rt_32_available;

    const std::uint32_t eff_vram = compute_effective_rt_vram_mb(hw);
    out.effective_rt_vram_budget_mb = eff_vram;

    const bool any_rt_api = hw.dxr_supported || hw.vulkan_rt_supported || hw.hip_rt_32_available;

    if (!hw.hw_raytracing_supported || !any_rt_api || eff_vram < 2048u) {
        out.tier = RtTier::Disabled;
        out.primary_backend = RtBackend::None;
        out.recommended_ray_scale = 0.0f;
        return out;
    }

    RtTier max_safe_tier = RtTier::HybridShadowsAo;
    if (!hw.is_integrated) {
        if (eff_vram >= 12288u &&
            (hw.amd_arch == AmdRtArch::Rdna4 || hw.vendor == RtVendor::Nvidia)) {
            max_safe_tier = RtTier::PathTracing;
        } else if (eff_vram >= 8192u) {
            max_safe_tier = RtTier::FullRayTracing;
        }
    }

    if (overrides.force_tier && is_valid_rt_tier(overrides.forced_tier)) {
        const auto requested = static_cast<std::uint8_t>(overrides.forced_tier);
        const auto capped = static_cast<std::uint8_t>(max_safe_tier);
        out.tier = (requested <= capped) ? overrides.forced_tier : max_safe_tier;
    } else {
        out.tier = max_safe_tier;
    }

    if (out.tier == RtTier::Disabled) {
        out.primary_backend = RtBackend::None;
        out.recommended_ray_scale = 0.0f;
        return out;
    }

    // Prefer graphics backends to the independent HIP compute backend.
    // Extension flags do not substitute for the base API being available.
    if (hw.dxr_supported) {
        out.primary_backend = hw.dxr_clas_ptlas_supported
            ? RtBackend::Dxr12ClasPtlas : RtBackend::Dxr11;
        out.use_mlas_or_clas = hw.dxr_clas_ptlas_supported;
    } else if (hw.vulkan_rt_supported) {
        const bool mlas = hw.vendor == RtVendor::Amd &&
                          hw.amd_arch == AmdRtArch::Rdna4 &&
                          hw.vk_amdx_mlas_supported;
        out.primary_backend = mlas ? RtBackend::VulkanMlas : RtBackend::VulkanRt;
        out.use_mlas_or_clas = mlas;
    } else if (hw.hip_rt_32_available) {
        out.primary_backend = RtBackend::HipRt32;
    }
    out.enable_bvh_compaction = hw.bvh_compaction_supported;

    // The currently documented FSR Ray Regeneration 1.2.1 targets
    // supported RX 9000-series or later GPUs on DX12/Windows 11.
    // A positive SDK/driver/platform probe is required in addition to
    // the known family and API. FP16 capability alone is insufficient.
    const bool dxr_backend = out.primary_backend == RtBackend::Dxr11 ||
                             out.primary_backend == RtBackend::Dxr12ClasPtlas;
    const bool known_supported_family = hw.vendor == RtVendor::Amd &&
                                        hw.amd_arch == AmdRtArch::Rdna4 &&
                                        !hw.is_integrated;
    out.enable_fsr_ray_regeneration =
        overrides.allow_ray_regeneration && dxr_backend &&
        known_supported_family && hw.fsr_ray_regeneration_supported &&
        hw.fp16_ml_denoiser_supported && eff_vram >= 8192u &&
        out.tier >= RtTier::FullRayTracing;

    // Radiance caching has its own independent SDK compatibility check.
    out.enable_fsr_radiance_caching =
        overrides.allow_radiance_caching && dxr_backend &&
        known_supported_family && hw.fsr_radiance_caching_supported &&
        out.tier == RtTier::PathTracing && eff_vram >= 12288u;

    // Final render-scale and internal ray-scale calculation
    if (out.tier == RtTier::PathTracing) {
        out.final_render_scale = out.enable_fsr_ray_regeneration
            ? std::clamp(valid_scale * 0.75f, 0.50f, 1.0f)
            : std::clamp(valid_scale * 0.67f, 0.50f, 1.0f);
        out.recommended_ray_scale = std::clamp(out.final_render_scale * 0.67f, 0.33f, 1.0f);
    } else if (out.tier == RtTier::FullRayTracing) {
        out.final_render_scale = out.enable_fsr_ray_regeneration
            ? std::clamp(valid_scale * 0.85f, 0.50f, 1.0f)
            : std::clamp(valid_scale * 0.75f, 0.50f, 1.0f);
        out.recommended_ray_scale = std::clamp(out.final_render_scale * 0.75f, 0.50f, 1.0f);
    } else {
        out.final_render_scale = hw.is_integrated
            ? std::clamp(valid_scale * 0.85f, 0.50f, 1.0f)
            : valid_scale;
        out.recommended_ray_scale = 0.50f;
    }

    return out;
}

} // namespace mtb
