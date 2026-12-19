#pragma once

// Fills graphics::AdapterFacts from the live D3D12 device: the adapter that
// created it (by LUID), DXR tier, UMA architecture, shader model 6.6 and the
// DXGI local-segment budget. Every field is a query result; a failed query
// leaves the field at its "unknown/unsupported" default.

#include "mtb_graphics_quality_session.hpp"

#include <windows.h>
#include <dxgi1_4.h>
#include <d3d12.h>
#include <wrl/client.h>

namespace mtb::graphics {

inline AdapterFacts query_adapter_facts(ID3D12Device* device) {
    AdapterFacts facts{};
    if (!device) return facts;

    Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
    Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))) &&
        SUCCEEDED(factory->EnumAdapterByLuid(device->GetAdapterLuid(), IID_PPV_ARGS(adapter.GetAddressOf())))) {
        DXGI_ADAPTER_DESC1 desc{};
        if (SUCCEEDED(adapter->GetDesc1(&desc))) {
            facts.description = desc.Description;
            facts.vendor_id = desc.VendorId;
            facts.device_id = desc.DeviceId;
            facts.dedicated_vram_bytes = desc.DedicatedVideoMemory;
            facts.shared_system_bytes = desc.SharedSystemMemory;
            facts.is_software = is_software_adapter(desc.VendorId, (desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0);
        }
        Microsoft::WRL::ComPtr<IDXGIAdapter3> adapter3;
        DXGI_QUERY_VIDEO_MEMORY_INFO local{};
        if (SUCCEEDED(adapter.As(&adapter3)) &&
            SUCCEEDED(adapter3->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &local)) &&
            local.Budget > 0) {
            facts.local_budget_bytes = local.Budget;
        }
    }

    D3D12_FEATURE_DATA_D3D12_OPTIONS5 options5{};
    if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5, &options5, sizeof(options5))))
        facts.dxr_tier_1_0 = options5.RaytracingTier >= D3D12_RAYTRACING_TIER_1_0;

    D3D12_FEATURE_DATA_ARCHITECTURE1 arch{};
    arch.NodeIndex = 0;
    if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE1, &arch, sizeof(arch))))
        facts.uma = arch.UMA != FALSE;

    D3D12_FEATURE_DATA_SHADER_MODEL model{D3D_SHADER_MODEL_6_6};
    if (SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL, &model, sizeof(model))))
        facts.shader_model_6_6 = model.HighestShaderModel >= D3D_SHADER_MODEL_6_6;

    return facts;
}

} // namespace mtb::graphics
