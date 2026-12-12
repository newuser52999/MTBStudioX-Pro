#pragma once
#include <windows.h>
#if __has_include(<dxcore.h>)
#include <dxcore.h>
#include <wrl/client.h>
#endif
namespace mtb {
enum class NpuStatus { Unknown, NotDetected, Detected };
inline NpuStatus detect_npu(){
#if defined(MTB_ENABLE_DXCORE_NPU)
 Microsoft::WRL::ComPtr<IDXCoreAdapterFactory> factory;
 if(FAILED(DXCoreCreateAdapterFactory(IID_PPV_ARGS(factory.GetAddressOf()))))return NpuStatus::Unknown;
 Microsoft::WRL::ComPtr<IDXCoreAdapterList> list;
 const GUID attribute=DXCORE_ADAPTER_ATTRIBUTE_D3D12_GENERIC_ML;
 if(FAILED(factory->CreateAdapterList(1,&attribute,IID_PPV_ARGS(list.GetAddressOf()))))return NpuStatus::Unknown;
 for(uint32_t i=0;i<list->GetAdapterCount();++i){
 Microsoft::WRL::ComPtr<IDXCoreAdapter> a;
 if(FAILED(list->GetAdapter(i,IID_PPV_ARGS(a.GetAddressOf()))))return NpuStatus::Unknown;
 bool hardware=false;
 if(FAILED(a->GetProperty(DXCoreAdapterProperty::IsHardware,&hardware)))return NpuStatus::Unknown;
 if(hardware&&!a->IsAttributeSupported(DXCORE_ADAPTER_ATTRIBUTE_D3D12_GRAPHICS))return NpuStatus::Detected;
 }
 return NpuStatus::NotDetected;
#else
 return NpuStatus::Unknown;
#endif
}
}
