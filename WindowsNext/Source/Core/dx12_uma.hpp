#pragma once
#include "dx12_device.hpp"
#include "intelligence/radeon_uma.hpp"

namespace mtb {
inline bool is_radeon_890m(const Dx12Device& device){
    DXGI_ADAPTER_DESC1 desc{};
    LARGE_INTEGER driver{};
    D3D12_FEATURE_DATA_ARCHITECTURE arch{};
    if(!device.describe(desc,driver)||desc.VendorId!=0x1002||
       FAILED(device.device()->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE,&arch,sizeof(arch))))return false;
    return ai::v2::gpu::radeon_890m(desc.VendorId,desc.DeviceId,
        !(desc.Flags&(DXGI_ADAPTER_FLAG_SOFTWARE|DXGI_ADAPTER_FLAG_REMOTE)),arch.UMA!=FALSE,desc.Description);
}
inline ai::v2::gpu::UmaMemory read_uma_memory(const Dx12Device& device){
    MEMORYSTATUSEX ram{};
    ram.dwLength=sizeof(ram);
    DXGI_QUERY_VIDEO_MEMORY_INFO local{};
    if(!GlobalMemoryStatusEx(&ram)||!device.memory(DXGI_MEMORY_SEGMENT_GROUP_LOCAL,local))return {};
    return {ram.ullTotalPhys,ram.ullAvailPhys,local.Budget,local.CurrentUsage};
}
}
