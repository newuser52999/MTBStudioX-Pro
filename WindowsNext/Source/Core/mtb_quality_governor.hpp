#pragma once

#include "mtb_hardware_quality.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace mtb {

struct TelemetrySample {
    float frame_time_ms = 16.67f;
    float p99_frame_time_ms = 16.67f;
    float process_cpu_pct = 0.0f; // normalized 0..100, not percentage across all cores
    float system_cpu_pct = 0.0f;
    // Optional timings: zero/invalid means unavailable. Use measured frame times.
    float gpu_frame_time_ms = 0.0f;
    float cpu_frame_time_ms = 0.0f;
};
struct GovernorSettings {
    float target_fps = 60.0f;
    float min_render_scale = 0.50f;
    float max_render_scale = 1.00f;
    float scale_step_down = 0.05f;
    float scale_step_up = 0.025f;
    float cpu_pressure_pct = 88.0f;
    float ema_alpha = 0.15f;
    std::uint32_t cooldown_frames = 30;
};
enum class GovernorPressure : std::uint8_t { Unknown, WithinBudget, CpuBound, GpuBound, MixedOrUnknown };

class QualityGovernor {
public:
    explicit QualityGovernor(const HardwareQualityInput& base_hw,
                             const GovernorSettings& settings = {}) noexcept
        : base_hw_(base_hw), settings_(sanitize_settings(settings)) {
        reset();
    }

    void reset() noexcept {
        baseline_cfg_ = evaluate_hardware_quality(base_hw_);
        baseline_cfg_.render_scale = std::clamp(
            baseline_cfg_.render_scale, settings_.min_render_scale, settings_.max_render_scale);
        baseline_cfg_.raytracing = evaluate_quality_rt(base_hw_, baseline_cfg_.preset,
                                                     baseline_cfg_.render_scale);
        current_cfg_ = baseline_cfg_;
        ema_frame_ms_ = target_frame_ms();
        ema_cpu_pct_ = 0.0f;
        frames_since_change_ = settings_.cooldown_frames;
        rt_shed_active_ = false;
        pressure_ = GovernorPressure::Unknown;
    }

    // Allocation-free policy update. The caller applies configuration changes
    // at a safe frame boundary; this method never dispatches or resizes a renderer.
    [[nodiscard]] const HardwareQualityConfig& update(const TelemetrySample& sample) noexcept {
        // A bad sample is not evidence to lower or restore quality.
        if (!positive_finite(sample.frame_time_ms)) return current_cfg_;
        if (frames_since_change_ < settings_.cooldown_frames) ++frames_since_change_;

        const float frame = std::clamp(sample.frame_time_ms, 0.5f, 500.0f);
        const float p99 = positive_finite(sample.p99_frame_time_ms)
            ? std::clamp(sample.p99_frame_time_ms, frame, 500.0f) : frame;
        const float a = settings_.ema_alpha;
        ema_frame_ms_ = a * (0.75f * frame + 0.25f * p99) + (1.0f - a) * ema_frame_ms_;
        const bool process_ok = valid_cpu_pct(sample.process_cpu_pct);
        const bool system_ok = valid_cpu_pct(sample.system_cpu_pct);
        const float current_cpu_pct = (std::max)(process_ok ? sample.process_cpu_pct : 0.0f,
                                                 system_ok ? sample.system_cpu_pct : 0.0f);
        if (process_ok || system_ok) {
            ema_cpu_pct_ = a * current_cpu_pct + (1.0f - a) * ema_cpu_pct_;
        }

        const float over = target_frame_ms() * 1.05f;
        const float under = target_frame_ms() * 0.82f;
        // An abrupt CPU spike must not be mistaken for a GPU bottleneck
        // before the CPU EMA catches up.
        const bool cpu_busy = ema_cpu_pct_ >= settings_.cpu_pressure_pct ||
                              current_cpu_pct >= settings_.cpu_pressure_pct;
        const bool gpu_measured = positive_finite(sample.gpu_frame_time_ms);
        const bool cpu_measured = positive_finite(sample.cpu_frame_time_ms);
        const bool cpu_slow = cpu_measured && sample.cpu_frame_time_ms > over;
        const bool gpu_slow = gpu_measured && sample.gpu_frame_time_ms > over;
        const bool over_frame = ema_frame_ms_ > over;

        // Measured per-device frame time is stronger evidence than total CPU %.
        // Without device timings, infer GPU pressure only if observed frames are
        // slow AND CPU utilization is known not to be elevated.
        const bool gpu_bound = over_frame &&
            (gpu_measured
                ? (gpu_slow && (!cpu_slow || sample.gpu_frame_time_ms >= sample.cpu_frame_time_ms))
                : (!cpu_slow && !cpu_busy && (process_ok || system_ok)));
        const bool cpu_bound = over_frame && !gpu_bound &&
            (cpu_slow || (!gpu_measured && cpu_busy));
        pressure_ = gpu_bound ? GovernorPressure::GpuBound :
                    cpu_bound ? GovernorPressure::CpuBound :
                    over_frame ? GovernorPressure::MixedOrUnknown :
                    GovernorPressure::WithinBudget;

        if (frames_since_change_ < settings_.cooldown_frames) return current_cfg_;
        if (gpu_bound) {
            if (current_cfg_.render_scale > settings_.min_render_scale + 1e-4f) {
                current_cfg_.render_scale = (std::max)(
                    settings_.min_render_scale, current_cfg_.render_scale - settings_.scale_step_down);
                refresh_rt();
                frames_since_change_ = 0;
            } else if (!rt_shed_active_ && current_cfg_.raytracing.tier != RtTier::Disabled) {
                rt_shed_active_ = true;
                refresh_rt(); // Clear the entire real-time recommendation, not just the tier.
                frames_since_change_ = 0;
            }
        } else if (ema_frame_ms_ < under && !cpu_slow && !gpu_slow && !cpu_busy &&
                   (process_ok || system_ok) &&
                   ema_cpu_pct_ < settings_.cpu_pressure_pct - 12.0f) {
            if (rt_shed_active_) {
                rt_shed_active_ = false;
                refresh_rt();
                frames_since_change_ = 0;
            } else {
                const float ceiling = baseline_cfg_.render_scale;
                if (current_cfg_.render_scale < ceiling - 1e-4f) {
                    current_cfg_.render_scale = (std::min)(
                        ceiling, current_cfg_.render_scale + settings_.scale_step_up);
                    refresh_rt();
                    frames_since_change_ = 0;
                }
            }
        }
        return current_cfg_;
    }

    [[nodiscard]] const HardwareQualityConfig& current_config() const noexcept { return current_cfg_; }
    [[nodiscard]] float smoothed_frame_time_ms() const noexcept { return ema_frame_ms_; }
    [[nodiscard]] float smoothed_cpu_pct() const noexcept { return ema_cpu_pct_; }
    [[nodiscard]] bool is_rt_shed() const noexcept { return rt_shed_active_; }
    [[nodiscard]] GovernorPressure pressure() const noexcept { return pressure_; }

private:
    static bool positive_finite(float v) noexcept { return std::isfinite(v) && v > 0.0f; }
    static bool valid_cpu_pct(float v) noexcept { return std::isfinite(v) && v >= 0.0f && v <= 100.0f; }
    float target_frame_ms() const noexcept { return 1000.0f / settings_.target_fps; }
    static GovernorSettings sanitize_settings(GovernorSettings s) noexcept {
        s.target_fps = (std::isfinite(s.target_fps) && s.target_fps >= 15.0f)
            ? std::clamp(s.target_fps, 15.0f, 360.0f) : 60.0f;
        s.min_render_scale = std::isfinite(s.min_render_scale)
            ? std::clamp(s.min_render_scale, 0.25f, 1.0f) : 0.50f;
        s.max_render_scale = std::isfinite(s.max_render_scale)
            ? std::clamp(s.max_render_scale, s.min_render_scale, 2.0f)
            : (std::max)(1.0f, s.min_render_scale);
        s.scale_step_down = positive_finite(s.scale_step_down)
            ? std::clamp(s.scale_step_down, 0.01f, 0.25f) : 0.05f;
        s.scale_step_up = positive_finite(s.scale_step_up)
            ? std::clamp(s.scale_step_up, 0.005f, 0.15f) : 0.025f;
        s.cpu_pressure_pct = std::isfinite(s.cpu_pressure_pct)
            ? std::clamp(s.cpu_pressure_pct, 50.0f, 99.0f) : 88.0f;
        s.ema_alpha = std::isfinite(s.ema_alpha)
            ? std::clamp(s.ema_alpha, 0.02f, 0.80f) : 0.15f;
        s.cooldown_frames = (std::max)(1u, s.cooldown_frames);
        return s;
    }
    void refresh_rt() noexcept {
        auto adjusted = base_hw_;
        if (rt_shed_active_) adjusted.allow_ray_tracing = false;
        current_cfg_.raytracing = evaluate_quality_rt(
            adjusted, current_cfg_.preset, current_cfg_.render_scale);
    }

    HardwareQualityInput base_hw_{};
    GovernorSettings settings_{};
    HardwareQualityConfig baseline_cfg_{};
    HardwareQualityConfig current_cfg_{};
    float ema_frame_ms_ = 16.67f;
    float ema_cpu_pct_ = 0.0f;
    std::uint32_t frames_since_change_ = 0;
    bool rt_shed_active_ = false;
    GovernorPressure pressure_ = GovernorPressure::Unknown;
};

} // namespace mtb
