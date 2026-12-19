#pragma once

#include "mtb_raytracing_capabilities.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mtb {

enum class QualityPreset : std::uint8_t { Low, Medium, High, Ultra, Custom };

struct HardwareQualityInput {
    RtHardwareProfile rt_hw{};
    bool allow_ray_tracing = true;
    bool allow_path_tracing = false;
    bool has_manual_preset = false;
    QualityPreset manual_preset = QualityPreset::Medium;
    float manual_render_scale = 0.0f;
};

struct HardwareQualityConfig {
    QualityPreset preset = QualityPreset::Low;
    std::uint8_t texture_tier = 0;
    std::uint8_t shadow_tier = 0;
    float render_scale = 1.0f;
    RtRecommendation raytracing{};
};

[[nodiscard]] constexpr bool is_valid_preset(QualityPreset p) noexcept {
    return static_cast<std::uint8_t>(p) <= static_cast<std::uint8_t>(QualityPreset::Custom);
}

// The quality selector owns the global render scale. The ray scale is a separate
// workload hint; never multiply the global scale by RT's final_render_scale again.
[[nodiscard]] inline RtRecommendation evaluate_quality_rt(
    const HardwareQualityInput& in, QualityPreset preset, float scale) noexcept {
    RtHardwareProfile hw = in.rt_hw;
    hw.target_render_scale = scale;
    RtOverrides overrides{};
    if (!in.allow_ray_tracing || preset == QualityPreset::Low) {
        overrides.force_tier = true;
        overrides.forced_tier = RtTier::Disabled;
    } else if (!in.allow_path_tracing) {
        overrides.force_tier = true;
        overrides.forced_tier = RtTier::FullRayTracing;
    }
    auto rt = evaluate_raytracing_plan(hw, overrides);
    rt.final_render_scale = scale;
    return rt;
}

[[nodiscard]] inline HardwareQualityConfig evaluate_hardware_quality(
    const HardwareQualityInput& in) noexcept {
    HardwareQualityConfig cfg{};
    const auto budget = compute_effective_rt_vram_mb(in.rt_hw);
    // Conservative recommendation, not an observed frame-rate benchmark.
    if (!in.rt_hw.is_integrated && budget >= 12288u) cfg.preset = QualityPreset::Ultra;
    else if (budget >= 6144u) cfg.preset = QualityPreset::High;
    else if (budget >= 4096u) cfg.preset = QualityPreset::Medium;

    if (in.has_manual_preset && is_valid_preset(in.manual_preset) &&
        in.manual_preset != QualityPreset::Custom) {
        cfg.preset = in.manual_preset;
    }
    switch (cfg.preset) {
        case QualityPreset::Ultra:
            cfg.texture_tier = cfg.shadow_tier = 3;
            cfg.render_scale = 1.0f;
            break;
        case QualityPreset::High:
            cfg.texture_tier = cfg.shadow_tier = 2;
            cfg.render_scale = in.rt_hw.is_integrated ? 0.85f : 1.0f;
            break;
        case QualityPreset::Medium:
            cfg.texture_tier = cfg.shadow_tier = 1;
            cfg.render_scale = 0.75f;
            break;
        case QualityPreset::Low:
        case QualityPreset::Custom:
        default:
            cfg.render_scale = 0.67f;
            break;
    }
    if (std::isfinite(in.manual_render_scale) && in.manual_render_scale > 0.0f) {
        cfg.render_scale = std::clamp(in.manual_render_scale, 0.25f, 2.0f);
    }
    cfg.raytracing = evaluate_quality_rt(in, cfg.preset, cfg.render_scale);
    return cfg;
}

} // namespace mtb
