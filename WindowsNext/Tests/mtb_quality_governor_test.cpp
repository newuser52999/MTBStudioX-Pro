#include "../Source/Core/mtb_quality_governor.hpp"

#include <cmath>
#include <cstdlib>
#include <iostream>
#include <limits>

namespace {
int failures = 0;
void check(bool pass, const char* name) {
    std::cout << (pass ? "[PASS] " : "[FAIL] ") << name << '\n';
    if (!pass) ++failures;
}
bool near(float a, float b) { return std::fabs(a-b) < 1e-5f; }
mtb::HardwareQualityInput apu() {
    mtb::HardwareQualityInput hw{};
    hw.rt_hw.vendor=mtb::RtVendor::Amd;
    hw.rt_hw.amd_arch=mtb::AmdRtArch::Rdna35Apu;
    hw.rt_hw.is_integrated=true;
    hw.rt_hw.hw_raytracing_supported=true;
    hw.rt_hw.dxr_supported=true;
    hw.rt_hw.hip_rt_32_available=true;
    hw.rt_hw.fp16_ml_denoiser_supported=true;
    hw.rt_hw.system_ram_mb=32768;
    return hw;
}
mtb::GovernorSettings fast_settings() {
    mtb::GovernorSettings s{};
    s.min_render_scale=0.75f; s.scale_step_down=0.10f; s.scale_step_up=0.05f;
    s.ema_alpha=0.5f; s.cooldown_frames=2;
    return s;
}
}

int main() {
    using namespace mtb;
    auto hw=apu();
    const auto base=evaluate_hardware_quality(hw);
    check(base.preset==QualityPreset::High && near(base.render_scale,0.85f),
          "Mock 32 GiB APU base policy");
    check(base.raytracing.tier==RtTier::HybridShadowsAo &&
          base.raytracing.primary_backend==RtBackend::Dxr11 &&
          !base.raytracing.enable_fsr_ray_regeneration,
          "APU hybrid DXR does not imply unsupported FSR");
    check(near(base.raytracing.final_render_scale,base.render_scale),
          "Global render scale has one owner");
    hw.has_manual_preset=true; hw.manual_preset=QualityPreset::Low;
    auto low=evaluate_hardware_quality(hw);
    check(low.raytracing.primary_backend==RtBackend::None &&
          low.raytracing.tier==RtTier::Disabled && low.raytracing.recommended_ray_scale==0.0f,
          "Low preset disables active ray tracing");
    hw.manual_preset=static_cast<QualityPreset>(255);
    check(evaluate_hardware_quality(hw).preset==QualityPreset::High,
          "Invalid preset falls back to auto");
    hw=apu(); hw.rt_hw.has_live_rt_budget=true; hw.rt_hw.live_rt_budget_mb=0;
    check(evaluate_hardware_quality(hw).raytracing.tier==RtTier::Disabled,
          "Exhausted live budget disables rendering recommendation");

    hw=apu();
    QualityGovernor gov(hw,fast_settings());
    const TelemetrySample heavy{28.0f,34.0f,35.0f,40.0f,27.0f,8.0f};
    (void)gov.update(heavy);
    check(near(gov.current_config().render_scale,0.75f) && !gov.is_rt_shed(),
          "GPU overload lowers resolution first");
    (void)gov.update(heavy);
    check(!gov.is_rt_shed(), "Cooldown prevents consecutive adjustments");
    (void)gov.update(heavy);
    const auto shed=gov.current_config();
    check(gov.is_rt_shed() && shed.raytracing.tier==RtTier::Disabled &&
          shed.raytracing.primary_backend==RtBackend::None &&
          !shed.raytracing.enable_fsr_ray_regeneration && !shed.raytracing.enable_fsr_radiance_caching &&
          !shed.raytracing.enable_bvh_compaction && !shed.raytracing.use_mlas_or_clas &&
          near(shed.raytracing.recommended_ray_scale,0.0f),
          "RT shed clears complete active recommendation");
    check(shed.raytracing.offline_hip_rt_available &&
          near(shed.raytracing.final_render_scale,shed.render_scale),
          "Offline HIP availability survives and scale stays coherent");
    const float before=gov.smoothed_frame_time_ms();
    (void)gov.update({std::numeric_limits<float>::quiet_NaN(),0.0f,-5.0f,999.0f,0.0f,0.0f});
    check(near(before,gov.smoothed_frame_time_ms()) && gov.is_rt_shed(),
          "Invalid frame sample does not change policy");
    const TelemetrySample fast{10.0f,11.0f,35.0f,40.0f,7.0f,6.0f};
    bool restored_before_scaling=false;
    for (int i=0;i<20;++i) {
        (void)gov.update(fast);
        if (!gov.is_rt_shed() && near(gov.current_config().render_scale,0.75f)) {
            restored_before_scaling=true;
        }
    }
    check(restored_before_scaling, "Recovery restores RT before increasing resolution");
    check(!gov.is_rt_shed() && near(gov.current_config().render_scale,0.85f) &&
          gov.current_config().raytracing.tier==RtTier::HybridShadowsAo &&
          near(gov.current_config().raytracing.final_render_scale,0.85f),
          "Recovery respects baseline and does not compound scaling");

    QualityGovernor cpu_only(hw,fast_settings());
    const TelemetrySample cpu_slow{32.0f,40.0f,95.0f,92.0f,5.0f,31.0f};
    for (int i=0;i<20;++i) (void)cpu_only.update(cpu_slow);
    check(cpu_only.pressure()==GovernorPressure::CpuBound &&
          near(cpu_only.current_config().render_scale,0.85f) && !cpu_only.is_rt_shed(),
          "Measured CPU bottleneck does not trigger futile GPU scaling");
    QualityGovernor no_measure(hw,fast_settings());
    for (int i=0;i<20;++i) (void)no_measure.update({32.0f,40.0f,95.0f,95.0f});
    check(no_measure.pressure()==GovernorPressure::CpuBound &&
          near(no_measure.current_config().render_scale,0.85f),
          "CPU saturation without GPU timing holds resolution");
    QualityGovernor unknown(hw,fast_settings());
    const float nan=std::numeric_limits<float>::quiet_NaN();
    for (int i=0;i<20;++i) (void)unknown.update({32.0f,40.0f,nan,nan});
    check(unknown.pressure()==GovernorPressure::MixedOrUnknown &&
          near(unknown.current_config().render_scale,0.85f),
          "Unknown CPU/GPU evidence does not invent a GPU bottleneck");
    QualityGovernor inferred(hw,fast_settings());
    for (int i=0;i<4;++i) (void)inferred.update({28.0f,34.0f,35.0f,40.0f});
    check(near(inferred.current_config().render_scale,0.75f),
          "Slow frames with low CPU load can conservatively lower resolution");

    hw.allow_ray_tracing=false;
    QualityGovernor rt_off(hw,fast_settings());
    for (int i=0;i<6;++i) (void)rt_off.update(heavy);
    for (int i=0;i<20;++i) (void)rt_off.update(fast);
    check(rt_off.current_config().raytracing.tier==RtTier::Disabled &&
          rt_off.current_config().raytracing.primary_backend==RtBackend::None &&
          !rt_off.is_rt_shed(), "User-disabled RT never returns on recovery");
    auto settings=fast_settings(); settings.max_render_scale=0.80f;
    QualityGovernor capped(apu(),settings);
    check(near(capped.current_config().render_scale,0.80f) &&
          near(capped.current_config().raytracing.final_render_scale,0.80f),
          "Initial scale clamp refreshes RT policy");
    settings.target_fps=nan; settings.min_render_scale=nan;
    settings.max_render_scale=nan; settings.ema_alpha=nan; settings.cooldown_frames=0;
    QualityGovernor sanitized(apu(),settings);
    (void)sanitized.update(fast);
    check(std::isfinite(sanitized.smoothed_frame_time_ms()) &&
          sanitized.current_config().render_scale>=0.50f, "Invalid settings sanitized");
    gov.reset();
    check(!gov.is_rt_shed() && near(gov.current_config().render_scale,0.85f) &&
          gov.pressure()==GovernorPressure::Unknown, "Reset restores coherent baseline");

    hw={}; hw.rt_hw.vendor=RtVendor::Amd; hw.rt_hw.amd_arch=AmdRtArch::Rdna4;
    hw.rt_hw.hw_raytracing_supported=true; hw.rt_hw.dxr_supported=true;
    hw.rt_hw.dedicated_vram_mb=16384;
    check(evaluate_hardware_quality(hw).raytracing.tier==RtTier::FullRayTracing,
          "Default policy does not opt into path tracing");
    hw.allow_path_tracing=true;
    check(evaluate_hardware_quality(hw).raytracing.tier==RtTier::PathTracing,
          "Explicit path tracing opt-in respects capable mock profile");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
