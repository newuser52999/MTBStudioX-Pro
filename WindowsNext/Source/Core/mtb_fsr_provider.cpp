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

constexpr bool fits(Resolution2D inner, Resolution2D outer) noexcept {
    return inner.width <= outer.width && inner.height <= outer.height;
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
        gpu_runtime_ = std::move(other.gpu_runtime_);
        is_software_adapter_ = other.is_software_adapter_;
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

Result<void> MtbLsrProProvider::set_gpu_runtime(std::unique_ptr<GpuUpscalerRuntime> runtime) {
    if (initialized_)
        return fail(LsrErrorCode::InvalidState, "Shut the provider down before changing its GPU runtime.");
    if (gpu_runtime_) gpu_runtime_->destroy();
    gpu_runtime_ = std::move(runtime);
    return {};
}

ActiveUpscaleBackend MtbLsrProProvider::try_gpu_runtime(const AdapterProfile& profile,
    const ProviderConfig& config, std::string& version, std::string& why) {
    version.clear();
    if (!gpu_runtime_) { why = "No FSR SDK runtime is bound."; return ActiveUpscaleBackend::None; }
    if (profile.is_software) {
        why = "Software adapter: the FSR SDK runtime is not used.";
        return ActiveUpscaleBackend::None;
    }
    Result<GpuUpscalerRuntimeInfo> created = Result<GpuUpscalerRuntimeInfo>::make_error({});
    try {
        created = gpu_runtime_->create(config);
    } catch (...) {
        gpu_runtime_->destroy();
        why = "FSR SDK runtime threw while creating its context.";
        return ActiveUpscaleBackend::None;
    }
    if (!created) {
        gpu_runtime_->destroy();
        why = "FSR SDK runtime refused: " + created.error().message;
        return ActiveUpscaleBackend::None;
    }
    const auto& name = created.value().provider_version_name;
    const auto backend = classify_fsr_provider_version(name);
    if (backend == ActiveUpscaleBackend::None) {
        gpu_runtime_->destroy();
        why = "FSR SDK runtime reported an unrecognised provider '" + name + "'.";
        return ActiveUpscaleBackend::None;
    }
    if (backend == ActiveUpscaleBackend::FsrEarlierAnalyticalFallback && !config.enable_earlier_fsr_fallback) {
        gpu_runtime_->destroy();
        why = "FSR SDK runtime runs " + name + "; earlier FSR is disabled.";
        return ActiveUpscaleBackend::None;
    }
    version = name;
    return backend;
}

Result<void> MtbLsrProProvider::initialize_with_profile(
    const AdapterProfile& profile, const ProviderConfig& config) {
    if (auto valid = validate_config(config); !valid) return valid;
    auto compatibility = evaluate_lsr_compatibility(profile,
        config.enable_earlier_fsr_fallback, config.enable_cpu_fallback);
    const bool cpu_possible = compatibility.recommended_backend == ActiveUpscaleBackend::CpuUpscaleFallback &&
        static_cast<bool>(cpu_fallback_hook_);
    if (!gpu_runtime_ || profile.is_software) {
        if (compatibility.recommended_backend != ActiveUpscaleBackend::CpuUpscaleFallback)
            return fail(LsrErrorCode::SdkNotAvailable, "Verified FSR SDK dispatch is not implemented.");
        if (!cpu_fallback_hook_)
            return fail(LsrErrorCode::InitializationFailed, "No CPU upscaling callback; no backend can produce output.");
    }
    // Commit only after all validation; previous active state survives
    // validation failures. With a GPU runtime the old context is released
    // first, because the runtime holds one context at a time.
    shutdown();
    std::string version, why;
    const auto gpu = try_gpu_runtime(profile, config, version, why);
    if (gpu == ActiveUpscaleBackend::None && !cpu_possible)
        return fail(LsrErrorCode::SdkNotAvailable, why + " No CPU upscaling fallback is available.");
    config_ = config;
    compatibility_ = std::move(compatibility);
    is_software_adapter_ = profile.is_software;
    if (gpu != ActiveUpscaleBackend::None) {
        compatibility_.recommended_backend = gpu;
        compatibility_.sdk_headers_compiled = true;
        compatibility_.fsr_4_1_2_eligible = gpu == ActiveUpscaleBackend::Fsr4_1_2_Ml;
        compatibility_.rationale = "FSR SDK runtime reports " + version + ".";
        telemetry_.active_backend = gpu;
        telemetry_.sdk_runtime_bound = true;
        telemetry_.sdk_provider_version = version;
    } else {
        if (gpu_runtime_) compatibility_.rationale = why + " " + compatibility_.rationale;
        telemetry_.active_backend = ActiveUpscaleBackend::CpuUpscaleFallback;
    }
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
    if (gpu_backend_active()) {
        // The SDK context is sized at creation: release it (after the GPU is
        // done with it) and create one for the new sizes.
        gpu_runtime_->destroy();
        Result<GpuUpscalerRuntimeInfo> created = Result<GpuUpscalerRuntimeInfo>::make_error({});
        try { created = gpu_runtime_->create(proposed); } catch (...) {}
        const auto backend = created ? classify_fsr_provider_version(created.value().provider_version_name)
                                     : ActiveUpscaleBackend::None;
        if (backend == telemetry_.active_backend) {
            telemetry_.sdk_provider_version = created.value().provider_version_name;
        } else {
            gpu_runtime_->destroy();
            telemetry_.sdk_runtime_bound = false;
            telemetry_.sdk_provider_version.clear();
            if (config_.enable_cpu_fallback && cpu_fallback_hook_ && !compatibility_.supported_modes.empty()) {
                telemetry_.active_backend = ActiveUpscaleBackend::CpuUpscaleFallback;
                compatibility_.recommended_backend = ActiveUpscaleBackend::CpuUpscaleFallback;
                compatibility_.rationale = "FSR SDK context could not be recreated at the new size; CPU fallback in use.";
            } else {
                shutdown();
                return fail(LsrErrorCode::InitializationFailed,
                            "FSR SDK context could not be recreated at the new size.");
            }
        }
    }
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
    const bool gpu = gpu_backend_active();
    if (gpu) {
        const auto& r = params.resources;
        if (!r.command_list || !r.unresolved_color || !r.depth_buffer || !r.motion_vectors || !r.output_color)
            return fail(LsrErrorCode::NullResource,
                        "FSR dispatch needs a command list, colour, depth, motion vectors and output.");
        if (!std::isfinite(params.motion_vector_scale.x) || !std::isfinite(params.motion_vector_scale.y) ||
            !std::isfinite(params.camera_near) || !std::isfinite(params.camera_far) ||
            !std::isfinite(params.camera_fov_vertical_radians) || !std::isfinite(params.view_space_to_meters) ||
            params.camera_near <= 0.0f || params.camera_far <= 0.0f || params.camera_near == params.camera_far ||
            params.camera_fov_vertical_radians <= 0.0f || params.view_space_to_meters <= 0.0f)
            return fail(LsrErrorCode::InvalidArgument, "Invalid camera or motion vector scale for FSR.");
    } else if (telemetry_.active_backend != ActiveUpscaleBackend::CpuUpscaleFallback) {
        return fail(LsrErrorCode::SdkNotAvailable, "No verified FSR SDK dispatch.");
    } else if (!cpu_fallback_hook_) {
        return fail(LsrErrorCode::DispatchFailed, "No CPU upscaling callback.");
    }

    auto forwarded = params;
    forwarded.reset_temporal_history = pending_temporal_reset_ ||
        params.reset_temporal_history ||
        params.render_resolution != telemetry_.current_render_resolution;
    // Keep reset pending if callback fails, including caller-requested resets.
    pending_temporal_reset_ = forwarded.reset_temporal_history;
    Result<void> result;
    try {
        result = gpu ? gpu_runtime_->dispatch(config_, forwarded)
                     : cpu_fallback_hook_(config_, forwarded);
    } catch (const std::exception& e) {
        return fail(LsrErrorCode::DispatchFailed, e.what());
    } catch (...) {
        return fail(LsrErrorCode::DispatchFailed, gpu ? "FSR SDK dispatch threw." : "CPU callback threw.");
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
    if (gpu_runtime_) gpu_runtime_->destroy();
    is_software_adapter_ = false;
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

FsrProviderVersion parse_fsr_provider_version(std::string_view name) noexcept {
    FsrProviderVersion v{};
    auto starts = [&](std::string_view prefix) {
        if (name.size() < prefix.size()) return false;
        for (std::size_t i = 0; i < prefix.size(); ++i) {
            char c = name[i];
            if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
            if (c != prefix[i]) return false;
        }
        return true;
    };
    // The SDK 2.4.0 runtime names its upscalers "3.1.6", "2.3.4" (seen on
    // Windows CI); its manual writes "FSR 4.1.2 *". Both forms are read.
    std::size_t i = starts("FSR ") ? 4 : 0;
    std::uint32_t parts[3] = {0, 0, 0};
    int count = 0;
    while (count < 3) {
        if (i >= name.size() || name[i] < '0' || name[i] > '9') return v;
        std::uint32_t value = 0;
        int digits = 0;
        while (i < name.size() && name[i] >= '0' && name[i] <= '9') {
            if (++digits > 6) return v;
            value = value * 10u + static_cast<std::uint32_t>(name[i] - '0');
            ++i;
        }
        parts[count++] = value;
        if (i < name.size() && name[i] == '.' && count < 3) { ++i; continue; }
        break;
    }
    if (count < 2) return v;
    std::string_view rest = name.substr(i);
    if (rest == " *") v.driver_provided = true;
    else if (!rest.empty()) return v;
    v.valid = true;
    v.major = parts[0];
    v.minor = parts[1];
    v.patch = parts[2];
    return v;
}

ActiveUpscaleBackend classify_fsr_provider_version(std::string_view name) noexcept {
    const auto v = parse_fsr_provider_version(name);
    if (!v.valid) return ActiveUpscaleBackend::None;
    if (v.major == 4) return ActiveUpscaleBackend::Fsr4_1_2_Ml;
    if (v.major == 3 || v.major == 2) return ActiveUpscaleBackend::FsrEarlierAnalyticalFallback;
    return ActiveUpscaleBackend::None;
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
