#include "../Source/Core/mtb_raytracing_capabilities.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>
int main() {
    using namespace mtb;
    int failures = 0;
    const auto check = [&failures](bool result, const char* name) {
        std::cout << (result ? "[PASS] " : "[FAIL] ") << name << '\n';
        if (!result) { ++failures; }
    };
    RtHardwareProfile hw{};
    hw.vendor=RtVendor::Amd; hw.amd_arch=AmdRtArch::Rdna35Apu;
    hw.is_integrated=true; hw.hw_raytracing_supported=true;
    hw.fp16_ml_denoiser_supported=true; hw.hip_rt_32_available=true;
    hw.system_ram_mb=32768;
    hw.target_render_scale=std::numeric_limits<float>::quiet_NaN();
    RtOverrides o{}; o.force_tier=true; o.forced_tier=RtTier::PathTracing;
    auto rec=evaluate_raytracing_plan(hw,o);
    check(rec.effective_rt_vram_budget_mb==8192u, "32 GiB mock UMA heuristic 8 GiB");
    check(rec.tier==RtTier::HybridShadowsAo, "APU path tracing override capped");
    check(!rec.enable_fsr_ray_regeneration, "HIP-only APU does not enable FSR Ray Regeneration");
    hw.hip_rt_32_available=false; hw.dxr_supported=true;
    rec=evaluate_raytracing_plan(hw,o);
    check(!rec.enable_fsr_ray_regeneration, "Radeon 890M DXR does not enable unsupported FSR Ray Regeneration");
    hw.is_integrated=false; hw.amd_arch=AmdRtArch::Rdna4; hw.dedicated_vram_mb=16384;
    hw.dxr_supported=false; hw.vk_amdx_mlas_supported=true; hw.vulkan_rt_supported=true;
    rec=evaluate_raytracing_plan(hw);
    check(!rec.enable_fsr_ray_regeneration, "Vulkan path does not enable DX12-only FSR Ray Regeneration");
    hw={}; hw.vendor=RtVendor::Nvidia; hw.hw_raytracing_supported=true;
    hw.fp16_ml_denoiser_supported=true; hw.dxr_supported=true; hw.dedicated_vram_mb=16384;
    rec=evaluate_raytracing_plan(hw);
    check(!rec.enable_fsr_ray_regeneration, "NVIDIA does not enable AMD RX 9000-specific Ray Regeneration");
    hw.hip_rt_32_available=true; o.forced_tier=RtTier::Disabled;
    rec=evaluate_raytracing_plan(hw,o);
    check(rec.primary_backend==RtBackend::None, "Explicit RT disable does not select active backend");
    hw={}; hw.hw_raytracing_supported=true; hw.vk_amdx_mlas_supported=true;
    hw.dedicated_vram_mb=8192;
    rec=evaluate_raytracing_plan(hw);
    check(rec.primary_backend!=RtBackend::HipRt32, "No HIP availability must never select HIP");
    check(rec.tier==RtTier::Disabled && rec.primary_backend==RtBackend::None,
          "Extension-only profile cannot activate rendering");
    hw={}; hw.vendor=RtVendor::Amd; hw.amd_arch=AmdRtArch::Rdna4;
    hw.hw_raytracing_supported=true; hw.dxr_supported=true;
    hw.fp16_ml_denoiser_supported=true; hw.dedicated_vram_mb=16384;
    rec=evaluate_raytracing_plan(hw);
    check(rec.tier==RtTier::PathTracing && !rec.enable_fsr_ray_regeneration &&
          !rec.enable_fsr_radiance_caching, "SDK features default off pending probe");
    hw.fsr_ray_regeneration_supported=true;
    rec=evaluate_raytracing_plan(hw);
    check(rec.enable_fsr_ray_regeneration && !rec.enable_fsr_radiance_caching,
          "Verified denoiser does not imply radiance caching support");
    hw.fsr_radiance_caching_supported=true;
    hw.dxr_clas_ptlas_supported=true;
    rec=evaluate_raytracing_plan(hw);
    check(rec.primary_backend==RtBackend::Dxr12ClasPtlas && rec.use_mlas_or_clas &&
          rec.enable_fsr_ray_regeneration && rec.enable_fsr_radiance_caching,
          "Mock verified RDNA4 DX12 capabilities select optional features");
    RtOverrides disable_denoiser{}; disable_denoiser.allow_ray_regeneration=false;
    rec=evaluate_raytracing_plan(hw,disable_denoiser);
    check(!rec.enable_fsr_ray_regeneration && rec.enable_fsr_radiance_caching,
          "Radiance caching has independent capability and user toggle");
    hw.has_live_rt_budget=true; hw.live_rt_budget_mb=0;
    rec=evaluate_raytracing_plan(hw);
    check(rec.tier==RtTier::Disabled && rec.primary_backend==RtBackend::None,
          "Live zero budget disables rendering instead of using heuristic");
    hw={}; hw.vendor=RtVendor::Amd; hw.amd_arch=AmdRtArch::Rdna35Apu;
    hw.is_integrated=true; hw.system_ram_mb=32768; hw.dedicated_vram_mb=512;
    hw.has_live_rt_budget=true; hw.live_rt_budget_mb=4096;
    hw.hw_raytracing_supported=true; hw.dxr_supported=true; hw.hip_rt_32_available=true;
    hw.target_render_scale=std::numeric_limits<float>::quiet_NaN();
    rec=evaluate_raytracing_plan(hw);
    check(rec.effective_rt_vram_budget_mb==4096 && rec.primary_backend==RtBackend::Dxr11 &&
          rec.offline_hip_rt_available && rec.tier==RtTier::HybridShadowsAo &&
          !rec.enable_fsr_ray_regeneration && rec.final_render_scale<=1.0f,
          "UMA live budget, DX12 preference and offline HIP availability");
    rec=evaluate_raytracing_plan(hw,o);
    check(rec.tier==RtTier::Disabled && rec.primary_backend==RtBackend::None &&
          rec.offline_hip_rt_available && !rec.enable_bvh_compaction,
          "Disabled real-time graphics retains only offline availability");
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
