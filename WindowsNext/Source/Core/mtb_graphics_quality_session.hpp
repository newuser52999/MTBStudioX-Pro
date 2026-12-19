#pragma once

// One place where the application asks the existing graphics providers what
// to render: the hardware quality selector and frame governor
// (mtb_quality_governor.hpp), the ray tracing policy
// (mtb_raytracing_capabilities.hpp, through the governor) and MTB LSR Pro
// (mtb_fsr_provider.hpp, through the CPU RGBA8 bridge). It adds no second
// governor, ledger or upscaler; it only enforces how they are driven:
//
//  * exactly one governor update per presented frame number (a repeat or an
//    older frame number is refused and counted, never applied twice);
//  * adapter facts come from real queries (DXGI/D3D12 on Windows) and are
//    never guessed: unknown UMA stays unknown, ray regeneration and radiance
//    caching stay off until an SDK confirms them;
//  * the upscaler reported is the provider's active backend: the CPU path
//    until the preview has a scaled render path. What the FSR SDK runtime
//    would run is reported separately, only as the runtime itself names it
//    (probe_fsr_runtime); a Microsoft/software adapter is never probed.
//
// Platform neutral (no Win32), so it is tested on Linux as well.

#include "mtb_fsr_provider.hpp"
#include "mtb_lsr_cpu_bridge.hpp"
#include "mtb_quality_governor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace mtb::graphics {

inline constexpr std::uint32_t kVendorAmd = 0x1002;
inline constexpr std::uint32_t kVendorNvidia = 0x10DE;
inline constexpr std::uint32_t kVendorIntel = 0x8086;
// Microsoft: WARP and the Basic Render/Display Driver. DXGI does not always
// set DXGI_ADAPTER_FLAG_SOFTWARE on these (CI runners' display adapter), so
// the vendor id alone marks them as software.
inline constexpr std::uint32_t kVendorMicrosoft = 0x1414;

[[nodiscard]] inline bool is_software_adapter(std::uint32_t vendor_id, bool dxgi_software_flag) noexcept {
    return dxgi_software_flag || vendor_id == kVendorMicrosoft;
}

// What the application measured about the active adapter. Every field is a
// query result; leave a field at its default when the query was not made.
struct AdapterFacts {
    std::wstring description{};
    std::uint32_t vendor_id = 0;
    std::uint32_t device_id = 0;
    std::uint64_t dedicated_vram_bytes = 0;
    std::uint64_t shared_system_bytes = 0;
    bool is_software = false;          // WARP or another software adapter
    bool dxr_tier_1_0 = false;         // D3D12_RAYTRACING_TIER_1_0 or later
    bool shader_model_6_6 = false;
    std::optional<bool> uma{};         // D3D12_FEATURE_ARCHITECTURE(1).UMA
    // DXGI QueryVideoMemoryInfo(LOCAL).Budget at start. On a UMA adapter the
    // dedicated size is only the firmware carve-out; the measured budget is
    // what the OS will actually give this process.
    std::optional<std::uint64_t> local_budget_bytes{};
};

[[nodiscard]] inline RtVendor rt_vendor(std::uint32_t vendor_id) noexcept {
    switch (vendor_id) {
        case kVendorAmd: return RtVendor::Amd;
        case kVendorNvidia: return RtVendor::Nvidia;
        case kVendorIntel: return RtVendor::Intel;
        default: return RtVendor::Unknown;
    }
}

[[nodiscard]] inline std::uint32_t to_mib(std::uint64_t bytes) noexcept {
    const auto mib = bytes / (1024ull * 1024ull);
    return mib > 0xffffffffull ? 0xffffffffu : static_cast<std::uint32_t>(mib);
}

// The architecture (RDNA generation) is not derived from a device id table:
// it stays None, so no tier that needs a known family is ever enabled.
[[nodiscard]] inline HardwareQualityInput quality_input_from(const AdapterFacts& facts) noexcept {
    AdapterFacts a = facts;
    a.is_software = is_software_adapter(a.vendor_id, a.is_software);
    HardwareQualityInput in{};
    auto& hw = in.rt_hw;
    hw.vendor = a.is_software ? RtVendor::Unknown : rt_vendor(a.vendor_id);
    hw.amd_arch = AmdRtArch::None;
    hw.is_integrated = a.uma.value_or(false);
    const bool dxr = a.dxr_tier_1_0 && !a.is_software;
    hw.hw_raytracing_supported = dxr;
    hw.dxr_supported = dxr;
    hw.dedicated_vram_mb = to_mib(a.dedicated_vram_bytes);
    hw.system_ram_mb = to_mib(a.shared_system_bytes);
    if (a.local_budget_bytes && *a.local_budget_bytes > 0) {
        hw.has_live_rt_budget = true;
        hw.live_rt_budget_mb = to_mib(*a.local_budget_bytes);
    }
    // Never set without an SDK/driver probe.
    hw.fsr_ray_regeneration_supported = false;
    hw.fsr_radiance_caching_supported = false;
    in.allow_ray_tracing = dxr;
    in.allow_path_tracing = false;
    return in;
}

[[nodiscard]] inline lsr::AdapterProfile lsr_profile_from(const AdapterFacts& a) {
    lsr::AdapterProfile p{};
    p.description = a.description;
    p.vendor_id = a.vendor_id;
    p.device_id = a.device_id;
    p.dedicated_vram_bytes = a.dedicated_vram_bytes;
    p.shared_system_ram_bytes = a.shared_system_bytes;
    p.is_software = is_software_adapter(a.vendor_id, a.is_software);
    p.supports_shader_model_6_6 = a.shader_model_6_6;
    p.supports_fp8_or_int8_ml = false;   // no verified query
    p.is_uma = a.uma;
    return p;
}

// Render size for a governor scale: rounded, at least 1x1, never above the
// output (the providers only upscale).
[[nodiscard]] inline lsr::Resolution2D scaled_resolution(lsr::Resolution2D output, float scale) noexcept {
    if (!output.valid()) return {};
    const float s = (std::isfinite(scale) && scale > 0.0f) ? (std::min)(scale, 1.0f) : 1.0f;
    auto dim = [s](std::uint32_t v) {
        const double scaled = std::floor(static_cast<double>(v) * s + 0.5);
        return static_cast<std::uint32_t>(std::clamp(scaled, 1.0, static_cast<double>(v)));
    };
    return {dim(output.width), dim(output.height)};
}

// What the FSR SDK runtime said it would run on this adapter, from creating
// a context and asking it (ffxQueryGetProviderVersion). Until the preview has
// a scaled render path with depth and motion vectors, the result is reported
// but the context is not kept: the active upscaler stays the CPU path.
struct FsrRuntimeProbe {
    bool attempted = false;
    lsr::ActiveUpscaleBackend backend = lsr::ActiveUpscaleBackend::None;
    std::string provider_version{};   // the runtime's own name, e.g. "FSR 3.1.6"
    std::string reason{};             // why there is no result
};

// runtime may be null (built without the SDK, DLL missing): pass the reason.
[[nodiscard]] inline FsrRuntimeProbe probe_fsr_runtime(lsr::GpuUpscalerRuntime* runtime,
                                                       const AdapterFacts& adapter,
                                                       lsr::Resolution2D output,
                                                       std::string unavailable_reason = {}) {
    FsrRuntimeProbe probe{};
    if (!runtime) {
        probe.reason = unavailable_reason.empty() ? "FSR SDK not bound" : std::move(unavailable_reason);
        return probe;
    }
    if (is_software_adapter(adapter.vendor_id, adapter.is_software)) {
        probe.reason = "software adapter: FSR runtime not probed";
        return probe;
    }
    if (!output.valid()) { probe.reason = "no output size"; return probe; }
    probe.attempted = true;
    lsr::ProviderConfig cfg{};
    cfg.output_resolution = output;
    cfg.max_render_resolution = output;
    cfg.quality_mode = lsr::QualityMode::Native;
    cfg.hdr_input_linear = false;
    cfg.sharpness = 0.0f;
    try {
        auto created = runtime->create(cfg);
        if (!created) {
            probe.reason = created.error().message;
        } else {
            probe.provider_version = created.value().provider_version_name;
            probe.backend = lsr::classify_fsr_provider_version(probe.provider_version);
            if (probe.backend == lsr::ActiveUpscaleBackend::None)
                probe.reason = "unrecognised FSR provider '" + probe.provider_version + "'";
        }
    } catch (...) {
        probe.reason = "FSR runtime threw";
    }
    runtime->destroy();
    return probe;
}

struct FramePlan {
    std::uint64_t frame = 0;                       // frame number this plan was made for
    HardwareQualityConfig config{};                // preset, tiers, scale and RT recommendation
    lsr::Resolution2D output{};
    lsr::Resolution2D render{};
    lsr::ActiveUpscaleBackend upscaler = lsr::ActiveUpscaleBackend::None;
    GovernorPressure pressure = GovernorPressure::Unknown;
    bool rt_shed = false;
    bool reset_history = false;                    // output or render size changed
    bool upscaler_ready = false;
};

class GraphicsQualitySession {
public:
    GraphicsQualitySession() = default;
    GraphicsQualitySession(const GraphicsQualitySession&) = delete;
    GraphicsQualitySession& operator=(const GraphicsQualitySession&) = delete;

    // Starts (or restarts) with the active adapter. The governor is built
    // once here; the LSR bridge is initialised for SDR RGBA8 at the output
    // size. A failed bridge leaves the governor running and the upscaler
    // reported as None, with the provider's reason kept.
    bool start(const AdapterFacts& adapter, lsr::Resolution2D output,
               const GovernorSettings& settings = {}) {
        stop();
        if (!output.valid()) return false;
        adapter_ = adapter;
        governor_ = std::make_unique<QualityGovernor>(quality_input_from(adapter), settings);
        bridge_ = std::make_unique<lsr::CpuRgba8Bridge>();
        lsr::ProviderConfig cfg{};
        cfg.output_resolution = output;
        cfg.max_render_resolution = output;
        cfg.quality_mode = lsr::QualityMode::Native;
        cfg.allow_dynamic_resolution = true;
        cfg.hdr_input_linear = false;
        cfg.sharpness = 0.0f;
        // There is no SDK binding to fall back from; only the CPU path is real.
        cfg.enable_earlier_fsr_fallback = false;
        cfg.enable_cpu_fallback = true;
        const auto init = bridge_->initialize(lsr_profile_from(adapter), cfg);
        upscaler_error_ = init ? std::string{} : init.error().message;
        plan_ = {};
        plan_.config = governor_->current_config();
        plan_.output = output;
        plan_.render = scaled_resolution(output, plan_.config.render_scale);
        plan_.upscaler = bridge_->initialized() ? bridge_->telemetry().active_backend
                                                : lsr::ActiveUpscaleBackend::None;
        plan_.upscaler_ready = bridge_->initialized();
        plan_.reset_history = true;
        started_ = true;
        return true;
    }

    void stop() noexcept {
        if (bridge_) bridge_->shutdown();
        bridge_.reset();
        governor_.reset();
        started_ = false;
        has_frame_ = false;
        plan_ = {};
        updates_ = refused_ = 0;
        upscaler_error_.clear();
        fsr_probe_ = {};
    }

    // Call once per presented frame with that frame's measurements. Applies
    // exactly one governor update for each new frame number; a repeat or an
    // older number changes nothing and returns the current plan.
    const FramePlan& update_for_frame(std::uint64_t frame, const TelemetrySample& sample,
                                      lsr::Resolution2D output) {
        if (!started_) return plan_;
        if (has_frame_ && frame <= last_frame_) { ++refused_; return plan_; }
        has_frame_ = true;
        last_frame_ = frame;
        const auto previous_output = plan_.output;
        const auto previous_render = plan_.render;
        bool reset = false;
        if (output.valid() && output != plan_.output) {
            if (bridge_ && bridge_->initialized()) {
                const auto resized = bridge_->resize_output(output, output);
                if (!resized) upscaler_error_ = resized.error().message;
            }
            plan_.output = output;
            reset = true;
        }
        plan_.config = governor_->update(sample);
        ++updates_;
        plan_.frame = frame;
        plan_.render = scaled_resolution(plan_.output, plan_.config.render_scale);
        plan_.pressure = governor_->pressure();
        plan_.rt_shed = governor_->is_rt_shed();
        plan_.upscaler_ready = bridge_ && bridge_->initialized() &&
                               bridge_->telemetry().current_output_resolution == plan_.output;
        plan_.upscaler = plan_.upscaler_ready ? bridge_->telemetry().active_backend
                                              : lsr::ActiveUpscaleBackend::None;
        plan_.reset_history = reset || previous_output != plan_.output ||
                              previous_render != plan_.render;
        return plan_;
    }

    // Upscales one SDR RGBA8 frame through LSR Pro's CPU path with the
    // current plan's sizes. src must be plan().render sized; dst becomes
    // plan().output sized. Refused when the bridge is not ready.
    [[nodiscard]] lsr::Result<void> upscale(const std::vector<std::uint8_t>& src,
                                            std::vector<std::uint8_t>& dst,
                                            float delta_time_ms = 16.666f) {
        if (!bridge_ || !plan_.upscaler_ready)
            return lsr::Result<void>::make_error({lsr::LsrErrorCode::InvalidState, 0,
                                                  "LSR upscaler is not ready."});
        lsr::FrameDispatchParams p{};
        p.render_resolution = plan_.render;
        p.output_resolution = plan_.output;
        p.delta_time_ms = delta_time_ms;
        p.reset_temporal_history = plan_.reset_history;
        return bridge_->dispatch(p, src, dst);
    }

    [[nodiscard]] bool started() const noexcept { return started_; }
    [[nodiscard]] const FramePlan& plan() const noexcept { return plan_; }
    [[nodiscard]] std::uint64_t governor_updates() const noexcept { return updates_; }
    [[nodiscard]] std::uint64_t refused_updates() const noexcept { return refused_; }
    [[nodiscard]] const std::string& upscaler_error() const noexcept { return upscaler_error_; }
    [[nodiscard]] const AdapterFacts& adapter() const noexcept { return adapter_; }
    // Records what the FSR SDK runtime reported for this adapter (see
    // probe_fsr_runtime). Kept until stop() or the next start().
    void set_fsr_probe(FsrRuntimeProbe probe) { fsr_probe_ = std::move(probe); }
    [[nodiscard]] const FsrRuntimeProbe& fsr_probe() const noexcept { return fsr_probe_; }
    // FSR is reported only once an SDK runtime is bound (never, today).
    [[nodiscard]] bool fsr_sdk_bound() const noexcept {
        return bridge_ && bridge_->telemetry().sdk_runtime_bound;
    }

    // One status line for the performance panel.
    [[nodiscard]] std::wstring status_text() const {
        if (!started_) return L"Graphics quality: not started";
        std::wstring t = L"Adapter: " + (adapter_.description.empty() ? std::wstring(L"unknown") : adapter_.description);
        if (is_software_adapter(adapter_.vendor_id, adapter_.is_software)) t += L" (software)";
        t += L" | Quality: ";
        t += preset_name(plan_.config.preset);
        t += L" | Render " + std::to_wstring(plan_.render.width) + L"x" + std::to_wstring(plan_.render.height) +
             L" of " + std::to_wstring(plan_.output.width) + L"x" + std::to_wstring(plan_.output.height) +
             L" (" + std::to_wstring(static_cast<int>(std::lround(plan_.config.render_scale * 100.0f))) + L"%)";
        t += L" | RT: ";
        t += rt_tier_name(plan_.config.raytracing.tier);
        if (plan_.config.raytracing.tier == RtTier::Disabled) {
            t += is_software_adapter(adapter_.vendor_id, adapter_.is_software) ? L" (software adapter)"
               : !adapter_.dxr_tier_1_0 ? L" (no DXR)"
               : plan_.rt_shed ? L" (shed by governor)"
               : plan_.config.preset == QualityPreset::Low ? L" (Low preset)"
               : plan_.config.raytracing.effective_rt_vram_budget_mb < 2048u ? L" (RT memory budget under 2 GiB)"
               : L"";
        }
        t += L" | Upscaler: ";
        if (!plan_.upscaler_ready) t += L"unavailable";
        else if (plan_.upscaler == lsr::ActiveUpscaleBackend::CpuUpscaleFallback) t += L"LSR CPU path";
        else t += std::wstring(lsr::to_string(plan_.upscaler).begin(), lsr::to_string(plan_.upscaler).end());
        t += L" | FSR runtime: ";
        if (fsr_probe_.backend != lsr::ActiveUpscaleBackend::None) {
            t += ascii_wide(fsr_probe_.provider_version);
            t += fsr_probe_.backend == lsr::ActiveUpscaleBackend::Fsr4_1_2_Ml ? L" (ML)" : L" (analytical)";
            t += L", reported by the SDK; not in use until a scaled render path exists";
        } else {
            t += fsr_probe_.reason.empty() ? std::wstring(L"FSR SDK not bound") : ascii_wide(fsr_probe_.reason);
        }
        t += L" | Governor: ";
        t += pressure_name(plan_.pressure);
        return t;
    }

    // Runtime names and reasons are ASCII; anything else is shown as '?'.
    [[nodiscard]] static std::wstring ascii_wide(const std::string& s) {
        std::wstring w;
        w.reserve(s.size());
        for (unsigned char c : s) w.push_back(c >= 0x20 && c < 0x7f ? static_cast<wchar_t>(c) : L'?');
        return w;
    }

    [[nodiscard]] static const wchar_t* preset_name(QualityPreset p) noexcept {
        switch (p) {
            case QualityPreset::Low: return L"Low";
            case QualityPreset::Medium: return L"Medium";
            case QualityPreset::High: return L"High";
            case QualityPreset::Ultra: return L"Ultra";
            case QualityPreset::Custom: return L"Custom";
        }
        return L"Unknown";
    }
    [[nodiscard]] static const wchar_t* rt_tier_name(RtTier t) noexcept {
        switch (t) {
            case RtTier::Disabled: return L"off";
            case RtTier::HybridShadowsAo: return L"hybrid shadows/AO";
            case RtTier::FullRayTracing: return L"full";
            case RtTier::PathTracing: return L"path tracing";
        }
        return L"unknown";
    }
    [[nodiscard]] static const wchar_t* pressure_name(GovernorPressure p) noexcept {
        switch (p) {
            case GovernorPressure::Unknown: return L"measuring";
            case GovernorPressure::WithinBudget: return L"within budget";
            case GovernorPressure::CpuBound: return L"CPU-bound";
            case GovernorPressure::GpuBound: return L"GPU-bound";
            case GovernorPressure::MixedOrUnknown: return L"over budget (cause unknown)";
        }
        return L"unknown";
    }

private:
    AdapterFacts adapter_{};
    std::unique_ptr<QualityGovernor> governor_{};
    std::unique_ptr<lsr::CpuRgba8Bridge> bridge_{};
    FramePlan plan_{};
    std::string upscaler_error_{};
    FsrRuntimeProbe fsr_probe_{};
    std::uint64_t last_frame_ = 0;
    std::uint64_t updates_ = 0;
    std::uint64_t refused_ = 0;
    bool has_frame_ = false;
    bool started_ = false;
};

} // namespace mtb::graphics
