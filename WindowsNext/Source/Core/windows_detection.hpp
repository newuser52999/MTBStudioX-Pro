#pragma once
#include "capabilities.hpp"
#include "graphics_adapter_ids.hpp"
#include <windows.h>
#include <dxgi1_2.h>
#include <d3d12.h>
namespace mtb::settings {
inline Capabilities detect_windows(){
 Capabilities c; IDXGIFactory1* factory=nullptr;
 if(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))){
  for(UINT i=0;;++i){IDXGIAdapter1* adapter=nullptr;
   if(FAILED(factory->EnumAdapters1(i,&adapter)))break;
   DXGI_ADAPTER_DESC1 desc{};
   if(SUCCEEDED(adapter->GetDesc1(&desc))&&!(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)){
    if(!mtb::system::is_basic_render_driver(desc.VendorId,desc.DeviceId))c.gpu=true;   // Basic Render Driver is not a GPU
    if(SUCCEEDED(D3D12CreateDevice(adapter,D3D_FEATURE_LEVEL_11_0,__uuidof(ID3D12Device),nullptr)))c.dx12=true;
   }
   adapter->Release();
  }factory->Release();
 }return c;
}
}
