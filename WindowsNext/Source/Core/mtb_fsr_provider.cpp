#include "mtb_fsr_provider.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>

namespace mtb::lsr {
namespace {
Result<void> fail(LsrErrorCode code, std::string message) {
    return Result<void>::make_error({code, 0, std::move(message)});
}

constexpr bool fits(Resolution2D small, Resolution2D large) noexcept {
    return small.width <= large.width && small.height <= large.height;
}

struct Scale { std::uint32_t numerator; std::uint32_t denominator; };

constexpr Scale scale_for(QualityMode mode) noexcept {
    switch (mode) {
        case QualityMode::Native: return {1, 1};
        case QualityMode::Quality: return {3, 2};
        case QualityMode::Balanced: return {17, 10};
        case QualityMode::Performance: return {2, 1};
        case QualityMode::UltraPerformance: return {3, 1};
        default: return {0, 1};
    }
}

// Exact integer rounding, including UINT32_MAX (float rounding could overflow).
std::uint32_t scale_dimension(std::uint32_t dimension, Scale scale) noexcept {
    const auto value = (static_cast<std::uint64_t>(dimension) * scale.denominator
        + scale.numerator / 2u) / scale.numerator;
    return static_cast<std::uint32_t>(std::max<std::uint64_t>(1, value));
}
} // namespace

CompatibilityReport evaluate_lsr_compatibility(const AdapterProfile& profile,
    bool allow_earlier_fsr_fallback, bool allow_cpu_fallback) {
    CompatibilityReport report{};
    if (profile.is_software || (profile.vendor_id != 0 && profile.vendor_id != kVendorIdAmd)) {
        report.gpu_category = GpuCategory::NonAmdOrSoftware;
    } else if (profile.vendor_id == kVendorIdAmd && profile.is_uma.has_value()) {
        report.gpu_category = *profile.is_uma ? GpuCategory::AmdIntegrated : GpuCategory::AmdDiscrete;
    }
    // The supplied SDK functions were explicit stubs. Neither shader/ML flags
    // nor a compile macro can substitute for a working runtime binding.
    if (allow_cpu_fallback) {
        report.recommended_backend = ActiveUpscaleBackend::CpuUpscaleFallback;
        report.supported_modes = {QualityMode::Native, QualityMode::Quality,
            QualityMode::Balanced, QualityMode::Performance, QualityMode::UltraPerformance};
        report.rationale = "No verified FSR runtime binding; CPU fallback requires a host callback.";
    } else {
        report.rationale = allow_earlier_fsr_fallback
            ? "No verified FSR runtime binding, including earlier FSR; CPU fallback disabled."
            : "No verified FSR runtime binding; fallbacks disabled.";
    }
    return report;
}

float quality_scale_factor(QualityMode mode) noexcept {
    const auto scale = scale_for(mode);
    return static_cast<float>(scale.numerator) / static_cast<float>(scale.denominator);
}

Resolution2D compute_render_resolution(Resolution2D out, QualityMode mode) noexcept {
    const auto scale = scale_for(mode);
    if (!out.valid() || !scale.numerator) { return {}; }
    return {scale_dimension(out.width, scale), scale_dimension(out.height, scale)};
}

MtbLsrProProvider::MtbLsrProProvider(CpuUpscaleHook hook)
    : cpu_fallback_hook_(std::move(hook)) {}

MtbLsrProProvider::MtbLsrProProvider(MtbLsrProProvider&& other) noexcept {
    *this = std::move(other);
}
MtbLsrProProvider& MtbLsrProProvider::operator=(MtbLsrProProvider&& other) noexcept {
    if (this != &other) {
        shutdown();
        initialized_ = other.initialized_;
        pending_temporal_reset_ = other.pending_temporal_reset_;
        config_ = other.config_;
        compatibility_ = std::move(other.compatibility_);
        telemetry_ = other.telemetry_;
        cpu_fallback_hook_ = std::move(other.cpu_fallback_hook_);
#if MTB_FSR_HAS_WIN32_D3D12
        device_ = std::move(other.device_);
        graphics_queue_ = std::move(other.graphics_queue_);
#endif
        other.shutdown();
    }
    return *this;
}

#if MTB_FSR_HAS_WIN32_D3D12
Result<void> MtbLsrProProvider::initialize(ID3D12Device* device,
    ID3D12CommandQueue* graphics_queue, const AdapterProfile& profile,
    const ProviderConfig& config) {
    if (!device || !graphics_queue) {
        return fail(LsrErrorCode::NullDeviceOrQueue, "Device and queue are required.");
    }
    // Take references before successful reinitialization may release old ones.
    Microsoft::WRL::ComPtr<ID3D12Device> new_device(device);
    Microsoft::WRL::ComPtr<ID3D12CommandQueue> new_queue(graphics_queue);
    auto result = initialize_with_profile(profile, config);
    if (result) {
        device_ = std::move(new_device);
        graphics_queue_ = std::move(new_queue);
    }
    return result;
}
#endif

Result<void> MtbLsrProProvider::validate_config(const ProviderConfig& cfg) {
    const auto preset = compute_render_resolution(cfg.output_resolution, cfg.quality_mode);
    if (!scale_for(cfg.quality_mode).numerator)
        return fail(LsrErrorCode::InvalidArgument, "Unknown quality mode.");
    if (!preset.valid() || !cfg.max_render_resolution.valid() ||
        !fits(cfg.max_render_resolution, cfg.output_resolution) ||
        !fits(preset, cfg.max_render_resolution)) {
        return fail(LsrErrorCode::UnsupportedResolution, "Invalid output, preset or maximum render dimensions.");
    }
    if (!std::isfinite(cfg.sharpness) || cfg.sharpness < 0.0f || cfg.sharpness > 1.0f)
        return fail(LsrErrorCode::InvalidArgument, "Sharpness must be finite and in [0,1].");
    return {};
}

Result<void> MtbLsrProProvider::initialize_with_profile(
    const AdapterProfile& profile, const ProviderConfig& config) {
    if (auto valid = validate_config(config); !valid) return valid;
    auto compatibility = evaluate_lsr_compatibility(profile,
        config.enable_earlier_fsr_fallback, config.enable_cpu_fallback);
    if (compatibility.recommended_backend != ActiveUpscaleBackend::CpuUpscaleFallback)
        return fail(LsrErrorCode::SdkNotAvailable, "Verified FSR SDK dispatch is not implemented.");
    if (!cpu_fallback_hook_)
        return fail(LsrErrorCode::InitializationFailed, "No CPU upscaling callback; no backend can produce output.");
    // Commit only after all validation; previous active state survives failures.
    shutdown();
    config_ = config;
    compatibility_ = std::move(compatibility);
    telemetry_.active_backend = ActiveUpscaleBackend::CpuUpscaleFallback;
    telemetry_.active_mode = config.quality_mode;
    telemetry_.current_output_resolution = config.output_resolution;
    telemetry_.current_render_resolution = compute_render_resolution(config.output_resolution, config.quality_mode);
    initialized_ = true;
    pending_temporal_reset_ = true;
    return {};
}

Result<void> MtbLsrProProvider::set_quality_mode(QualityMode mode) {
    if (!initialized_) return fail(LsrErrorCode::InvalidState, "Provider is not initialized.");
    auto proposed = config_;
    proposed.quality_mode = mode;
    if (auto valid = validate_config(proposed); !valid) return valid;
    if (mode == config_.quality_mode) return {};
    config_ = proposed;
    telemetry_.active_mode = mode;
    telemetry_.current_render_resolution = compute_render_resolution(config_.output_resolution, mode);
    pending_temporal_reset_ = true;
    return {};
}

Result<void> MtbLsrProProvider::resize_output(Resolution2D output, Resolution2D max_render) {
    if (!initialized_) return fail(LsrErrorCode::InvalidState, "Provider is not initialized.");
    auto proposed = config_;
    proposed.output_resolution = output;
    proposed.max_render_resolution = max_render;
    if (auto valid = validate_config(proposed); !valid) return valid;
    if (output == config_.output_resolution && max_render == config_.max_render_resolution) return {};
    config_ = proposed;
    telemetry_.current_output_resolution = output;
    telemetry_.current_render_resolution = compute_render_resolution(output, config_.quality_mode);
    ++telemetry_.resize_events;
    pending_temporal_reset_ = true;
    return {};
}

void MtbLsrProProvider::request_temporal_reset() noexcept {
    if (initialized_) pending_temporal_reset_ = true;
}

Result<void> MtbLsrProProvider::validate_dispatch(const FrameDispatchParams& params) const {
    if (!initialized_) return fail(LsrErrorCode::InvalidState, "Provider is not initialized.");
    if (!params.render_resolution.valid() || params.output_resolution != config_.output_resolution ||
        !fits(params.render_resolution, config_.max_render_resolution) ||
        !fits(params.render_resolution, config_.output_resolution) ||
        (!config_.allow_dynamic_resolution && params.render_resolution !=
            compute_render_resolution(config_.output_resolution, config_.quality_mode))) {
        return fail(LsrErrorCode::UnsupportedResolution, "Dispatch dimensions exceed configured constraints.");
    }
    if (!std::isfinite(params.jitter.x) || !std::isfinite(params.jitter.y) ||
        !std::isfinite(params.exposure_value) || params.exposure_value <= 0.0f ||
        !std::isfinite(params.delta_time_ms) || params.delta_time_ms < 0.0f)
        return fail(LsrErrorCode::InvalidArgument, "Invalid jitter, exposure or delta time.");
    return {};
}

Result<void> MtbLsrProProvider::dispatch(const FrameDispatchParams& params) {
    if (auto valid = validate_dispatch(params); !valid) return valid;
    if (telemetry_.active_backend != ActiveUpscaleBackend::CpuUpscaleFallback)
        return fail(LsrErrorCode::SdkNotAvailable, "No verified FSR SDK dispatch.");
    if (!cpu_fallback_hook_)
        return fail(LsrErrorCode::DispatchFailed, "No CPU upscaling callback.");

    auto forwarded = params;
    forwarded.reset_temporal_history = pending_temporal_reset_ ||
        params.reset_temporal_history ||
        params.render_resolution != telemetry_.current_render_resolution;
    // Keep reset pending if callback fails, including caller-requested resets.
    pending_temporal_reset_ = forwarded.reset_temporal_history;
    Result<void> result;
    try {
        result = cpu_fallback_hook_(config_, forwarded);
    } catch (const std::exception& e) {
        return fail(LsrErrorCode::DispatchFailed, e.what());
    } catch (...) {
        return fail(LsrErrorCode::DispatchFailed, "CPU callback threw.");
    }
    if (!result) return result;
    if (forwarded.reset_temporal_history) ++telemetry_.temporal_resets;
    pending_temporal_reset_ = false;
    telemetry_.current_render_resolution = params.render_resolution;
    telemetry_.current_output_resolution = params.output_resolution;
    ++telemetry_.dispatch_count;
    return {};
}

void MtbLsrProProvider::shutdown() noexcept {
    initialized_ = false;
    pending_temporal_reset_ = false;
    telemetry_ = {};
    compatibility_.gpu_category = GpuCategory::Unknown;
    compatibility_.recommended_backend = ActiveUpscaleBackend::None;
    compatibility_.fsr_4_1_2_eligible = false;
    compatibility_.uses_optimized_igpu_model = false;
    compatibility_.sdk_headers_compiled = false;
    compatibility_.supported_modes.clear();
    compatibility_.rationale.clear();
#if MTB_FSR_HAS_WIN32_D3D12
    graphics_queue_.Reset();
    device_.Reset();
#endif
}

std::string_view to_string(QualityMode mode) noexcept {
    switch (mode) {
        case QualityMode::Native: return "Native (1.0x)";
        case QualityMode::Quality: return "Quality (1.5x)";
        case QualityMode::Balanced: return "Balanced (1.7x)";
        case QualityMode::Performance: return "Performance (2.0x)";
        case QualityMode::UltraPerformance: return "Ultra Performance (3.0x)";
        default: return "Unknown";
    }
}
std::string_view to_string(ActiveUpscaleBackend backend) noexcept {
    switch (backend) {
        case ActiveUpscaleBackend::Fsr4_1_2_Ml: return "FSR 4.1.2 ML";
        case ActiveUpscaleBackend::FsrEarlierAnalyticalFallback: return "FSR Earlier Analytical Fallback";
        case ActiveUpscaleBackend::CpuUpscaleFallback: return "CPU Upscale Fallback";
        case ActiveUpscaleBackend::None: return "None";
        default: return "Unknown";
    }
}
std::string_view to_string(GpuCategory category) noexcept {
    switch (category) {
        case GpuCategory::AmdDiscrete: return "AMD Discrete";
        case GpuCategory::AmdIntegrated: return "AMD Integrated";
        case GpuCategory::NonAmdOrSoftware: return "Non-AMD or Software";
        case GpuCategory::Unknown: return "Unknown";
        default: return "Unknown";
    }
}
std::string_view to_string(LsrErrorCode code) noexcept {
    switch (code) {
        case LsrErrorCode::None: return "None";
        case LsrErrorCode::InvalidArgument: return "InvalidArgument";
        case LsrErrorCode::InvalidState: return "InvalidState";
        case LsrErrorCode::NullDeviceOrQueue: return "NullDeviceOrQueue";
        case LsrErrorCode::NullResource: return "NullResource";
        case LsrErrorCode::UnsupportedResolution: return "UnsupportedResolution";
        case LsrErrorCode::SdkNotAvailable: return "SdkNotAvailable";
        case LsrErrorCode::InitializationFailed: return "InitializationFailed";
        case LsrErrorCode::DispatchFailed: return "DispatchFailed";
        default: return "Unknown";
    }
}
} // namespace mtb::lsr
