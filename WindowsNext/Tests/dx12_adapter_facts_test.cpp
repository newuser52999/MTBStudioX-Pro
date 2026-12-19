// Windows only: query_adapter_facts on a real D3D12 device. CI runners have
// no GPU, so this runs on WARP and checks that a software adapter is
// reported as one: no hardware RT, LSR CPU path only.
#include "../Source/Core/dx12_device.hpp"
#include "../Source/Core/dx12_adapter_facts.hpp"

#include <cstdio>

int main() {
    using namespace mtb::graphics;
    const auto none = query_adapter_facts(nullptr);
    if (none.vendor_id || none.dxr_tier_1_0 || none.uma.has_value()) return 1;

    mtb::Dx12Device warp;
    if (!warp.start_warp()) { std::puts("WARP device unavailable; skipped"); return 0; }
    const auto facts = query_adapter_facts(warp.device());
    if (!facts.is_software || facts.vendor_id != 0x1414) return 2;
    if (facts.description.empty()) return 3;
    if (!facts.uma.has_value()) return 4;   // ARCHITECTURE1 answers on WARP
    std::printf("WARP: DXR %d, UMA %d, SM6.6 %d, budget %s\n", int(facts.dxr_tier_1_0),
                int(facts.uma.value_or(false)), int(facts.shader_model_6_6),
                facts.local_budget_bytes ? "measured" : "unavailable");

    GraphicsQualitySession session;
    if (!session.start(facts, {1280, 720})) return 5;
    session.update_for_frame(1, {}, {1280, 720});
    if (session.governor_updates() != 1) return 6;
    // Never hardware ray tracing on a software adapter, even if WARP offers DXR.
    if (session.plan().config.raytracing.tier != mtb::RtTier::Disabled) return 7;
    if (session.plan().upscaler != mtb::lsr::ActiveUpscaleBackend::CpuUpscaleFallback) return 8;
    if (session.fsr_sdk_bound()) return 9;
    const auto text = session.status_text();
    if (text.find(L"software adapter") == std::wstring::npos) return 10;
    std::puts("dx12_adapter_facts_test: passed (WARP; no hardware result)");
    return 0;
}
