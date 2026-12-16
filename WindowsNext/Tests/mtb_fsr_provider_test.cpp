#include "../Source/Core/mtb_fsr_provider.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <utility>

using namespace mtb::lsr;

int main() {
    int failures = 0;
    int checks = 0;
    const auto check = [&](bool condition, const char* name) {
        ++checks;
        std::cout << (condition ? "[PASS] " : "[FAIL] ") << name << '\n';
        if (!condition) ++failures;
    };
    const auto failed_with = [](const Result<void>& r, LsrErrorCode code) {
        return !r && r.error().code == code;
    };

    const auto sample = Result<int>::make_value(17);
    check(sample && sample.value() == 17, "generic Result value");
    const auto error = Result<int>::make_error({LsrErrorCode::InvalidArgument, 0, "bad"});
    check(!error && error.error().code == LsrErrorCode::InvalidArgument, "generic Result error");

    AdapterProfile amd{};
    amd.vendor_id = kVendorIdAmd;
    amd.dedicated_vram_bytes = 2ULL * 1024 * 1024 * 1024;
    amd.shared_system_ram_bytes = 32ULL * 1024 * 1024 * 1024;
    amd.is_uma = true;
    amd.supports_shader_model_6_6 = true;
    amd.supports_fp8_or_int8_ml = true;
    const auto cap = evaluate_lsr_compatibility(amd);
    check(cap.gpu_category == GpuCategory::AmdIntegrated &&
          !cap.fsr_4_1_2_eligible && !cap.uses_optimized_igpu_model &&
          !cap.sdk_headers_compiled &&
          cap.recommended_backend == ActiveUpscaleBackend::CpuUpscaleFallback,
          "UMA from explicit probe; mock ML flags cannot activate FSR");
    amd.is_uma.reset();
    check(evaluate_lsr_compatibility(amd).gpu_category == GpuCategory::Unknown,
          "unverified UMA remains unknown");
    amd.is_uma = false;
    check(evaluate_lsr_compatibility(amd).gpu_category == GpuCategory::AmdDiscrete,
          "verified non-UMA classification");
    check(evaluate_lsr_compatibility(amd, true, false).recommended_backend ==
          ActiveUpscaleBackend::None, "earlier FSR cannot be selected without binding");
    amd.is_software = true;
    check(evaluate_lsr_compatibility(amd).gpu_category == GpuCategory::NonAmdOrSoftware,
          "software overrides AMD vendor flags");
    amd.is_software = false;
    amd.vendor_id = 0x10DE;
    check(evaluate_lsr_compatibility(amd).recommended_backend ==
          ActiveUpscaleBackend::CpuUpscaleFallback, "generic GPU can use host CPU path");

    const Resolution2D fourk{3840,2160};
    check(compute_render_resolution(fourk, QualityMode::Native) == fourk, "Native");
    check(compute_render_resolution(fourk, QualityMode::Quality) == Resolution2D{2560,1440}, "Quality");
    check(compute_render_resolution(fourk, QualityMode::Balanced) == Resolution2D{2259,1271}, "Balanced");
    check(compute_render_resolution(fourk, QualityMode::Performance) == Resolution2D{1920,1080}, "Performance");
    check(compute_render_resolution(fourk, QualityMode::UltraPerformance) == Resolution2D{1280,720}, "Ultra");
    const auto max = std::numeric_limits<std::uint32_t>::max();
    check(compute_render_resolution({max,max}, QualityMode::Native) == Resolution2D{max,max},
          "UINT32_MAX native round-trip without overflow");
    check(!compute_render_resolution(fourk, static_cast<QualityMode>(99)).valid(), "invalid quality enum");
    check(!compute_render_resolution({0,1}, QualityMode::Quality).valid(), "zero dimension");

    ProviderConfig cfg{};
    cfg.output_resolution = {4,4};
    cfg.max_render_resolution = {4,4};
    cfg.quality_mode = QualityMode::Performance;

    MtbLsrProProvider no_hook;
    check(failed_with(no_hook.initialize_with_profile(amd, cfg), LsrErrorCode::InitializationFailed) &&
          no_hook.active_backend() == ActiveUpscaleBackend::None, "no callback cannot initialize");
    auto gpu_only = cfg;
    gpu_only.enable_cpu_fallback = false;
    check(failed_with(no_hook.initialize_with_profile(amd, gpu_only), LsrErrorCode::SdkNotAvailable),
          "GPU-only request returns explicit unavailable error");

    const std::array<unsigned,4> input{10,20,30,40};
    std::array<unsigned,16> output{};
    const std::array<unsigned,16> expected{10,10,20,20,10,10,20,20,30,30,40,40,30,30,40,40};
    bool reject = false;
    bool throw_on_dispatch = false;
    bool saw_reset = false;
    int calls = 0;
    // Test-only real small-image processor. Production should adapt existing
    // cpu_upscale.hpp rather than copy a second resize implementation.
    MtbLsrProProvider provider([&](const ProviderConfig&, const FrameDispatchParams& frame) -> Result<void> {
        ++calls;
        saw_reset = frame.reset_temporal_history;
        if (throw_on_dispatch) throw std::runtime_error("callback failure");
        if (reject || frame.render_resolution != Resolution2D{2,2} ||
            frame.output_resolution != Resolution2D{4,4}) {
            return Result<void>::make_error({LsrErrorCode::DispatchFailed,0,"test callback rejected"});
        }
        for (std::size_t y=0; y<4; ++y)
            for (std::size_t x=0; x<4; ++x)
                output[y*4+x] = input[(y/2)*2+x/2];
        return {};
    });
    FrameDispatchParams frame{};
    frame.render_resolution = {2,2};
    frame.output_resolution = {4,4};
    check(failed_with(provider.dispatch(frame), LsrErrorCode::InvalidState), "dispatch before init");
    check(provider.initialize_with_profile(amd,cfg).has_value() &&
          provider.active_backend() == ActiveUpscaleBackend::CpuUpscaleFallback &&
          !provider.telemetry().sdk_runtime_bound, "real callback selected; no SDK binding claim");
    reject = true;
    check(failed_with(provider.dispatch(frame), LsrErrorCode::DispatchFailed) &&
          saw_reset && provider.telemetry().dispatch_count == 0 &&
          provider.telemetry().temporal_resets == 0, "failed initial dispatch retains reset and counters");
    reject = false;
    check(provider.dispatch(frame).has_value() && output == expected && saw_reset &&
          provider.telemetry().dispatch_count == 1 && provider.telemetry().temporal_resets == 1,
          "retry produces exact image and commits initial reset");
    check(provider.dispatch(frame).has_value() && !saw_reset &&
          provider.telemetry().dispatch_count == 2, "unchanged frame does not reset");
    frame.reset_temporal_history = true;
    throw_on_dispatch = true;
    check(failed_with(provider.dispatch(frame), LsrErrorCode::DispatchFailed) &&
          provider.telemetry().dispatch_count == 2, "callback exception converted to error");
    throw_on_dispatch = false;
    frame.reset_temporal_history = false;
    check(provider.dispatch(frame).has_value() && saw_reset &&
          provider.telemetry().temporal_resets == 2, "caller reset survives callback exception");
    const int previous_calls = calls;
    frame.render_resolution = {5,2};
    check(failed_with(provider.dispatch(frame), LsrErrorCode::UnsupportedResolution) &&
          calls == previous_calls, "oversized dispatch rejected before callback");
    frame.render_resolution = {2,2};
    frame.exposure_value = std::numeric_limits<float>::quiet_NaN();
    check(failed_with(provider.dispatch(frame), LsrErrorCode::InvalidArgument) &&
          calls == previous_calls, "nonfinite frame rejected before callback");
    frame.exposure_value = 1;
    check(failed_with(provider.resize_output({4,4},{1,1}), LsrErrorCode::UnsupportedResolution) &&
          provider.telemetry().resize_events == 0, "resize failure preserves state");
    check(failed_with(provider.set_quality_mode(static_cast<QualityMode>(99)), LsrErrorCode::InvalidArgument) &&
          provider.telemetry().active_mode == QualityMode::Performance, "invalid mode preserves state");
    check(failed_with(provider.initialize_with_profile(amd,gpu_only), LsrErrorCode::SdkNotAvailable) &&
          provider.initialized() && provider.telemetry().dispatch_count == 3,
          "failed reinitialization preserves active provider");
    check(provider.resize_output({4,4},{3,3}).has_value() &&
          provider.telemetry().resize_events == 1, "valid resize counted");
    check(failed_with(provider.set_quality_mode(QualityMode::Native), LsrErrorCode::UnsupportedResolution),
          "mode cannot exceed max render");
    provider.request_temporal_reset();
    check(provider.dispatch(frame).has_value() && saw_reset && output == expected, "resize and explicit reset forwarded");
    MtbLsrProProvider moved(std::move(provider));
    check(!provider.initialized() && provider.active_backend() == ActiveUpscaleBackend::None &&
          moved.initialized() && moved.dispatch(frame).has_value(), "move transfers active callback");
    cfg.allow_dynamic_resolution = false;
    check(moved.initialize_with_profile(amd,cfg).has_value(), "static preset initialization");
    frame.render_resolution = {3,3};
    check(failed_with(moved.dispatch(frame),LsrErrorCode::UnsupportedResolution),
          "static mode rejects different render dimensions");
    moved.shutdown();
    check(!moved.initialized() && moved.active_backend() == ActiveUpscaleBackend::None &&
          !moved.telemetry().sdk_runtime_bound, "shutdown clears active backend and telemetry");
    std::cout << checks - failures << "/" << checks << " checks passed\n";
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
