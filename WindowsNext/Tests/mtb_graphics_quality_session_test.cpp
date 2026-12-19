// GraphicsQualitySession: one governor update per frame, honest adapter
// facts, RT policy through the governor, LSR Pro CPU path sizes.
// CPU only: no GPU, SDK or driver is used or claimed.
#include "../Source/Core/mtb_graphics_quality_session.hpp"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

using namespace mtb;
using namespace mtb::graphics;

namespace {
int failures = 0;
void check(bool ok, int id, const char* what) {
    if (!ok) { std::fprintf(stderr, "check %d failed: %s\n", id, what); ++failures; }
}
constexpr std::uint64_t MiB = 1024ull * 1024ull;

// Shaped like the target machine (Radeon 890M, 32 GB UMA) as Windows reports
// it: small firmware carve-out, half the RAM as shared memory, DXR tier 1.1.
AdapterFacts uma_apu() {
    AdapterFacts a;
    a.description = L"AMD Radeon(TM) 890M Graphics";
    a.vendor_id = kVendorAmd;
    a.device_id = 0x150E;
    a.dedicated_vram_bytes = 512 * MiB;
    a.shared_system_bytes = 16384 * MiB;
    a.dxr_tier_1_0 = true;
    a.shader_model_6_6 = true;
    a.uma = true;
    a.local_budget_bytes = 14000 * MiB;
    return a;
}
AdapterFacts warp() {
    AdapterFacts a;
    a.description = L"Microsoft Basic Render Driver";
    a.vendor_id = 0x1414;
    a.is_software = true;
    a.dxr_tier_1_0 = true;   // WARP can expose DXR; it is still not hardware RT
    a.shared_system_bytes = 16384 * MiB;
    return a;
}
TelemetrySample sample(float frame_ms, float cpu_pct, float gpu_ms = 0.0f, float cpu_ms = 0.0f) {
    TelemetrySample s;
    s.frame_time_ms = frame_ms;
    s.p99_frame_time_ms = frame_ms;
    s.process_cpu_pct = cpu_pct;
    s.system_cpu_pct = cpu_pct;
    s.gpu_frame_time_ms = gpu_ms;
    s.cpu_frame_time_ms = cpu_ms;
    return s;
}
} // namespace

int main() {
    // Adapter facts -> hardware quality input, no guessing.
    {
        const auto in = quality_input_from(uma_apu());
        check(in.rt_hw.vendor == RtVendor::Amd && in.rt_hw.amd_arch == AmdRtArch::None, 1,
              "AMD vendor, architecture not guessed from the device id");
        check(in.rt_hw.is_integrated && in.rt_hw.dxr_supported && in.rt_hw.hw_raytracing_supported, 2,
              "queried UMA and DXR carried over");
        check(in.rt_hw.has_live_rt_budget && in.rt_hw.live_rt_budget_mb == 14000, 3, "measured budget used");
        check(!in.rt_hw.fsr_ray_regeneration_supported && !in.rt_hw.fsr_radiance_caching_supported, 4,
              "FSR ray features never assumed");
        const auto sw = quality_input_from(warp());
        check(sw.rt_hw.vendor == RtVendor::Unknown && !sw.rt_hw.dxr_supported && !sw.allow_ray_tracing, 5,
              "a software adapter is never hardware RT");
        AdapterFacts unknown_uma = uma_apu();
        unknown_uma.uma.reset();
        check(!quality_input_from(unknown_uma).rt_hw.is_integrated, 6, "unknown UMA is not assumed");
        check(!lsr_profile_from(unknown_uma).is_uma.has_value(), 7, "LSR profile keeps UMA unknown");
        check(lsr_profile_from(uma_apu()).is_uma.value_or(false) &&
                  !lsr_profile_from(uma_apu()).supports_fp8_or_int8_ml, 8, "LSR profile from queries only");
    }
    // Render size rounding.
    {
        check(scaled_resolution({1920, 1080}, 0.75f) == lsr::Resolution2D{1440, 810}, 9, "75% of 1080p");
        check(scaled_resolution({1920, 1080}, 1.5f) == lsr::Resolution2D{1920, 1080}, 10, "never above output");
        check(scaled_resolution({1920, 1080}, std::nanf("")) == lsr::Resolution2D{1920, 1080}, 11, "NaN = native");
        check(scaled_resolution({3, 3}, 0.01f) == lsr::Resolution2D{1, 1}, 12, "at least 1x1");
        check(!scaled_resolution({0, 1080}, 0.5f).valid(), 13, "invalid output stays invalid");
    }
    // Not started: nothing happens.
    {
        GraphicsQualitySession s;
        s.update_for_frame(1, sample(16, 20), {1280, 720});
        check(!s.started() && s.governor_updates() == 0, 14, "no update before start");
        check(!s.start(uma_apu(), {0, 0}), 15, "start refuses an empty output");
        check(s.status_text().find(L"not started") != std::wstring::npos, 16, "status says not started");
    }
    // Target-shaped APU: Medium preset, hybrid RT on DXR, CPU LSR path.
    {
        GraphicsQualitySession s;
        check(s.start(uma_apu(), {1920, 1080}), 17, "starts");
        const auto& p = s.plan();
        check(p.config.preset == QualityPreset::Medium && std::fabs(p.config.render_scale - 0.75f) < 1e-6f, 18,
              "UMA policy cap (25% of shared memory) gives Medium at 75%");
        check(p.config.raytracing.tier == RtTier::HybridShadowsAo &&
                  p.config.raytracing.primary_backend == RtBackend::Dxr11, 19,
              "integrated GPU capped at hybrid shadows/AO on DXR");
        check(!p.config.raytracing.enable_fsr_ray_regeneration &&
                  !p.config.raytracing.enable_fsr_radiance_caching, 20, "no FSR ray features without SDK");
        check(p.upscaler_ready && p.upscaler == lsr::ActiveUpscaleBackend::CpuUpscaleFallback, 21,
              "LSR Pro active backend is the CPU path");
        check(!s.fsr_sdk_bound(), 22, "FSR SDK never reported as bound");
        check(p.render == lsr::Resolution2D{1440, 810} && p.reset_history, 23, "render size from the preset");
        const auto text = s.status_text();
        check(text.find(L"Medium") != std::wstring::npos && text.find(L"FSR SDK not bound") != std::wstring::npos &&
                  text.find(L"hybrid") != std::wstring::npos, 24, "status line is honest");
    }
    // Exactly one governor update per frame number.
    {
        GraphicsQualitySession s;
        s.start(uma_apu(), {1280, 720});
        s.update_for_frame(10, sample(16, 30), {1280, 720});
        s.update_for_frame(10, sample(40, 30), {1280, 720});
        s.update_for_frame(9, sample(40, 30), {1280, 720});
        check(s.governor_updates() == 1 && s.refused_updates() == 2, 25, "repeat and older frames refused");
        check(s.plan().frame == 10, 26, "plan stays on frame 10");
        s.update_for_frame(11, sample(16, 30), {1280, 720});
        check(s.governor_updates() == 2 && s.plan().frame == 11, 27, "next frame updates once");
        // frame 0 is a valid first frame after a restart.
        s.start(uma_apu(), {1280, 720});
        s.update_for_frame(0, sample(16, 30), {1280, 720});
        check(s.governor_updates() == 1 && s.refused_updates() == 0, 28, "restart clears the counters");
    }
    // GPU-bound frames lower the render size after the cooldown; RT shed last.
    {
        GovernorSettings g;
        g.target_fps = 60.0f;
        g.cooldown_frames = 5;
        GraphicsQualitySession s;
        s.start(uma_apu(), {1920, 1080}, g);
        const auto start_render = s.plan().render;
        std::uint64_t frame = 1;
        bool saw_reset = false;
        for (; frame <= 400; ++frame) {
            const auto& p = s.update_for_frame(frame, sample(30.0f, 20.0f, 29.0f, 6.0f), {1920, 1080});
            if (p.reset_history && frame > 1) saw_reset = true;
        }
        const auto& p = s.plan();
        check(p.pressure == GovernorPressure::GpuBound, 29, "measured GPU time read as GPU-bound");
        check(p.render.width < start_render.width && std::fabs(p.config.render_scale - 0.5f) < 1e-4f, 30,
              "render scale reaches the governor minimum");
        check(p.render == lsr::Resolution2D{960, 540}, 31, "render size follows the scale");
        check(saw_reset, 32, "a render size change resets temporal history");
        check(p.rt_shed && p.config.raytracing.tier == RtTier::Disabled, 33, "RT shed after the scale floor");
        check(s.status_text().find(L"shed by governor") != std::wstring::npos, 34, "status names the shed");
        check(s.governor_updates() == 400, 35, "one update per frame over 400 frames");
        // Recovery: fast frames with low CPU bring RT back first.
        for (std::uint64_t i = 0; i < 200; ++i, ++frame)
            s.update_for_frame(frame, sample(8.0f, 20.0f, 7.0f, 4.0f), {1920, 1080});
        check(!s.plan().rt_shed && s.plan().config.raytracing.tier == RtTier::HybridShadowsAo, 36,
              "RT restored when frames recover");
        check(s.plan().config.render_scale > 0.5f, 37, "scale climbs back");
        // A bad sample changes nothing.
        const auto before = s.plan().config.render_scale;
        s.update_for_frame(frame++, sample(std::nanf(""), 20.0f), {1920, 1080});
        check(s.plan().config.render_scale == before, 38, "NaN frame time ignored");
    }
    // Output resize goes through LSR Pro's resize_output.
    {
        GraphicsQualitySession s;
        s.start(uma_apu(), {1280, 720});
        s.update_for_frame(1, sample(16, 20), {1280, 720});
        const auto& p = s.update_for_frame(2, sample(16, 20), {1600, 900});
        check(p.output == lsr::Resolution2D{1600, 900} && p.reset_history && p.upscaler_ready, 39,
              "resize applied, history reset, upscaler ready");
        const auto& q = s.update_for_frame(3, sample(16, 20), {1600, 900});
        check(!q.reset_history, 40, "no reset when nothing changed");
        s.update_for_frame(4, sample(16, 20), {0, 0});
        check(s.plan().output == lsr::Resolution2D{1600, 900}, 41, "an empty window size keeps the last output");
    }
    // CPU upscale through the plan's sizes.
    {
        GraphicsQualitySession s;
        s.start(uma_apu(), {64, 36});
        const auto& p = s.update_for_frame(1, sample(16, 20), {64, 36});
        std::vector<std::uint8_t> src(std::size_t(p.render.width) * p.render.height * 4, 200), dst;
        check(static_cast<bool>(s.upscale(src, dst)), 42, "CPU upscale succeeds");
        check(dst.size() == std::size_t(64) * 36 * 4 && dst[0] == 200, 43, "output sized to the window");
        std::vector<std::uint8_t> wrong(16, 0), untouched{1, 2, 3};
        check(!s.upscale(wrong, untouched) && untouched.size() == 3, 44, "wrong source size refused, dst kept");
        GraphicsQualitySession idle;
        check(!idle.upscale(src, dst), 45, "not started refuses");
    }
    // Software adapter and no-DXR adapter.
    {
        GraphicsQualitySession s;
        s.start(warp(), {1280, 720});
        check(s.plan().config.raytracing.tier == RtTier::Disabled, 46, "WARP: RT off");
        check(s.status_text().find(L"software adapter") != std::wstring::npos, 47, "status names the software adapter");
        check(s.plan().upscaler == lsr::ActiveUpscaleBackend::CpuUpscaleFallback, 48, "WARP: CPU path only");
        AdapterFacts no_dxr = uma_apu();
        no_dxr.dxr_tier_1_0 = false;
        s.start(no_dxr, {1280, 720});
        check(s.plan().config.raytracing.tier == RtTier::Disabled &&
                  s.status_text().find(L"no DXR") != std::wstring::npos, 49, "no DXR: RT off, said so");
        AdapterFacts low_budget = uma_apu();
        low_budget.local_budget_bytes = 1024 * MiB;
        low_budget.shared_system_bytes = 4096 * MiB;
        s.start(low_budget, {1280, 720});
        check(s.plan().config.preset == QualityPreset::Low &&
                  s.status_text().find(L"(Low preset)") != std::wstring::npos, 50, "Low preset named as the reason");
        check(s.status_text().find(L"Adapter: AMD Radeon(TM) 890M Graphics") == 0, 51, "status names the adapter");
    }

    if (failures) { std::fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    std::puts("mtb_graphics_quality_session_test: all checks passed");
    return 0;
}
