#pragma once
#include "dx12_device.hpp"
#include "dx12_resize_resources.hpp"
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
// Query committed texture sizes once per job or changed image, never per
// presented frame. The preview renders directly from the output texture.
enum class UmaWork {Resize,Preview};
inline std::uint64_t dx12_uma_bytes(ID3D12Device* device,UmaWork work,
                                    UINT w,UINT h,UINT dw=0,UINT dh=0){
    using namespace ai::v2::gpu;
    auto estimate=work==UmaWork::Resize?uma_resize_bytes(w,h,dw,dh):uma_preview_bytes(w,h,dw,dh);
    if(!estimate||!device)return 0;
    auto account=[&](UINT width,UINT height,bool output){
        const auto desc=dx12_resize_texture(width,height,output);
        const auto info=device->GetResourceAllocationInfo(0,1,&desc);
        return uma_with_allocation(estimate,width,height,info.SizeInBytes);
    };
    estimate=account(w,h,false);
    if(estimate&&dw)estimate=account(dw,dh,true);
    return estimate;
}
inline ai::v2::gpu::UmaMemory read_uma_memory(const Dx12Device& device){
    MEMORYSTATUSEX ram{};
    ram.dwLength=sizeof(ram);
    DXGI_QUERY_VIDEO_MEMORY_INFO local{};
    if(!GlobalMemoryStatusEx(&ram)||!device.memory(DXGI_MEMORY_SEGMENT_GROUP_LOCAL,local))return {};
    return {ram.ullTotalPhys,ram.ullAvailPhys,local.Budget,local.CurrentUsage};
}
}
