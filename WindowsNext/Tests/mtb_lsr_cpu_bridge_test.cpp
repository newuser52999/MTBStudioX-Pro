#include "../Source/Core/mtb_lsr_cpu_bridge.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <type_traits>
#include <vector>

using namespace mtb::lsr;

static_assert(!std::is_copy_constructible<CpuRgba8Bridge>::value, "bound callback must not be copied");
static_assert(!std::is_move_constructible<CpuRgba8Bridge>::value, "bound callback must not be moved");

int main() {
    int failed = 0;
    int count = 0;
    const auto check = [&](bool ok, const char* name) {
        ++count;
        if (!ok) ++failed;
        std::cout << (ok ? "[PASS] " : "[FAIL] ") << name << '\n';
    };
    const auto error = [](const Result<void>& r, LsrErrorCode code) {
        return !r && r.error().code == code;
    };

    AdapterProfile profile{};
    profile.vendor_id = kVendorIdAmd;
    profile.is_uma = true;
    profile.supports_shader_model_6_6 = true;
    profile.supports_fp8_or_int8_ml = true;

    ProviderConfig cfg{};
    cfg.output_resolution = {4,4};
    cfg.max_render_resolution = {2,2};
    cfg.quality_mode = QualityMode::Performance;
    cfg.hdr_input_linear = false;
    cfg.sharpness = 0.0f;

    FrameDispatchParams frame{};
    frame.render_resolution = {2,2};
    frame.output_resolution = {4,4};
    const CpuRgba8Bridge::Pixels input{0,192,17,0, 64,128,17,64,
                                      128,64,17,128, 192,0,17,192};
    const std::array<std::uint8_t,16> expected_red{
        0,16,48,64, 32,48,80,96, 96,112,144,160, 128,144,176,192};
    CpuRgba8Bridge::Pixels expected;
    for (const auto red : expected_red) {
        expected.push_back(red);
        expected.push_back(static_cast<std::uint8_t>(192u-red));
        expected.push_back(17);
        expected.push_back(red);
    }
    CpuRgba8Bridge::Pixels output{7,8,9};
    const auto sentinel = output;
    CpuRgba8Bridge bridge(80); // 2x2 input (16) + 4x4 output (64)
    check(error(bridge.dispatch(frame,input,output),LsrErrorCode::InvalidState) &&
          output == sentinel,"dispatch before init preserves output");

    auto bad = cfg;
    bad.hdr_input_linear = true;
    check(error(bridge.initialize(profile,bad),LsrErrorCode::InvalidArgument),
          "HDR input rejected");
    bad = cfg;
    bad.sharpness = 0.25f;
    check(error(bridge.initialize(profile,bad),LsrErrorCode::InvalidArgument),
          "unsupported sharpening rejected");
    bad = cfg;
    bad.sharpness = std::numeric_limits<float>::quiet_NaN();
    check(error(bridge.initialize(profile,bad),LsrErrorCode::InvalidArgument),
          "nonfinite sharpening rejected");
    bad = cfg;
    bad.enable_cpu_fallback = false;
    check(error(bridge.initialize(profile,bad),LsrErrorCode::SdkNotAvailable),
          "GPU-only configuration explicitly unsupported");
    CpuRgba8Bridge insufficient(79);
    check(error(insufficient.initialize(profile,cfg),LsrErrorCode::UnsupportedResolution),
          "combined frame budget enforced before init");
    CpuRgba8Bridge zero_budget(0);
    check(error(zero_budget.initialize(profile,cfg),LsrErrorCode::UnsupportedResolution),
          "zero frame budget rejected");

    check(bridge.initialize(profile,cfg).has_value() &&
          bridge.telemetry().active_backend == ActiveUpscaleBackend::CpuUpscaleFallback &&
          !bridge.telemetry().sdk_runtime_bound && !bridge.compatibility().fsr_4_1_2_eligible,
          "CPU backend active without claiming FSR GPU SDK");
    auto invalid_bytes = input;
    invalid_bytes.pop_back();
    check(error(bridge.dispatch(frame,invalid_bytes,output),LsrErrorCode::InvalidArgument) &&
          output == sentinel && bridge.telemetry().dispatch_count == 0 &&
          bridge.telemetry().temporal_resets == 0,"short input rejected transactionally");
    invalid_bytes = input;
    invalid_bytes.push_back(1);
    check(error(bridge.dispatch(frame,invalid_bytes,output),LsrErrorCode::InvalidArgument) &&
          output == sentinel,"oversized input rejected");
    frame.jitter.x = 0.125f;
    check(error(bridge.dispatch(frame,input,output),LsrErrorCode::InvalidArgument) &&
          output == sentinel,"jitter rejected");
    frame.jitter.x = 0;
    frame.exposure_value = 2;
    check(error(bridge.dispatch(frame,input,output),LsrErrorCode::InvalidArgument) &&
          output == sentinel,"non-neutral exposure rejected");
    frame.exposure_value = 1;
    int marker=0;
#if MTB_FSR_HAS_WIN32_D3D12
    frame.resources.output_color = reinterpret_cast<ID3D12Resource*>(&marker);
#else
    frame.resources.output_color = &marker;
#endif
    check(error(bridge.dispatch(frame,input,output),LsrErrorCode::InvalidArgument) &&
          output == sentinel,"GPU output handle is never treated as CPU pixels");
    frame.resources.output_color = nullptr;
    check(bridge.dispatch(frame,input,output).has_value() && output == expected &&
          bridge.telemetry().dispatch_count == 1 && bridge.telemetry().temporal_resets == 1,
          "real RGBA bilinear output and alpha match independent expected image");
    auto in_place = input;
    check(bridge.dispatch(frame,in_place,in_place).has_value() && in_place == expected &&
          bridge.telemetry().dispatch_count == 2,"in-place resizing via existing CPU implementation");

    auto bad_frame = frame;
    bad_frame.render_resolution = {3,2};
    check(error(bridge.dispatch(bad_frame,input,output),LsrErrorCode::UnsupportedResolution) &&
          output == expected && bridge.telemetry().dispatch_count == 2,
          "frame exceeds configured render dimensions");
    bad_frame = frame;
    bad_frame.output_resolution = {16385,4};
    check(error(bridge.dispatch(bad_frame,input,output),LsrErrorCode::UnsupportedResolution) &&
          output == expected,"mismatched output dimensions rejected");
    check(error(bridge.resize_output({5,5},{2,2}),LsrErrorCode::UnsupportedResolution) &&
          bridge.telemetry().resize_events == 0,"resize cannot exceed byte cap");
    check(error(bridge.set_quality_mode(QualityMode::Native),LsrErrorCode::UnsupportedResolution) &&
          bridge.telemetry().active_mode == QualityMode::Performance,"quality cannot exceed max render");
    bad = cfg;
    bad.output_resolution = {16385,4};
    check(error(bridge.initialize(profile,bad),LsrErrorCode::UnsupportedResolution) &&
          bridge.initialized() && bridge.telemetry().dispatch_count == 2,"oversized reinit preserves prior state");
    const CpuRgba8Bridge::Pixels solid{23,47,99,127};
    frame.render_resolution = {1,1};
    const CpuRgba8Bridge::Pixels constant = [] {
        CpuRgba8Bridge::Pixels result;
        for (int i=0;i<16;++i) result.insert(result.end(),{23,47,99,127});
        return result;
    }();
    check(bridge.dispatch(frame,solid,output).has_value() && output == constant &&
          bridge.telemetry().dispatch_count == 3 && bridge.telemetry().temporal_resets == 2,
          "dynamic smaller source resizes real pixels and resets route telemetry");
    bridge.request_temporal_reset();
    check(bridge.dispatch(frame,solid,output).has_value() && output == constant &&
          bridge.telemetry().temporal_resets == 3,"explicit reset retained in provider telemetry");
    check(bridge.resize_output({3,3},{2,2}).has_value() &&
          bridge.telemetry().resize_events == 1, "valid output resize");
    check(bridge.set_quality_mode(QualityMode::Quality).has_value() &&
          bridge.telemetry().active_mode == QualityMode::Quality, "valid new quality mode");
    frame.render_resolution = {2,2};
    frame.output_resolution = {3,3};
    check(bridge.dispatch(frame,input,output).has_value() && output.size() == 36 &&
          output[16] == 96 && output[17] == 96 && output[18] == 17 && output[19] == 96,
          "resized output has exact center RGBA");
    const auto final_output = output;
    bridge.shutdown();
    check(!bridge.initialized() && bridge.telemetry().active_backend == ActiveUpscaleBackend::None &&
          error(bridge.dispatch(frame,input,output),LsrErrorCode::InvalidState) && output == final_output,
          "shutdown leaves output unchanged");

    CpuRgba8Bridge native;
    cfg.quality_mode = QualityMode::Native;
    cfg.output_resolution = {2,2};
    cfg.max_render_resolution = {2,2};
    cfg.allow_dynamic_resolution = false;
    frame.render_resolution = {2,2};
    frame.output_resolution = {2,2};
    check(native.initialize(profile,cfg).has_value() && native.dispatch(frame,input,output).has_value() &&
          output == input,"native spatial copy produces exact pixels");
    frame.render_resolution = {1,1};
    check(error(native.dispatch(frame,solid,output),LsrErrorCode::UnsupportedResolution) &&
          output == input,"static native mode rejects smaller render input");
    std::cout << count-failed << "/" << count << " checks passed\n";
    return failed ? EXIT_FAILURE : EXIT_SUCCESS;
}
