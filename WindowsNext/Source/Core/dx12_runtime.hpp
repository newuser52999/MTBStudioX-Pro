#pragma once
#include "engine_services.hpp"
#include <windows.h>
#include <dxgi1_2.h>
#include <d3d12.h>
#include <wrl/client.h>
namespace mtb {
class Dx12Runtime {
 Microsoft::WRL::ComPtr<ID3D12Device> device_;
 Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue_;
public:
 bool start(){
  if(device_&&queue_)return true;
  Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
  if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))return false;
  for(UINT i=0;;++i){
   Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
   if(FAILED(factory->EnumAdapters1(i,adapter.GetAddressOf())))break;
   DXGI_ADAPTER_DESC1 desc{};
   if(FAILED(adapter->GetDesc1(&desc))||(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE))continue;
   Microsoft::WRL::ComPtr<ID3D12Device> dev;
   if(FAILED(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(dev.GetAddressOf()))))continue;
   D3D12_COMMAND_QUEUE_DESC q{};q.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
   Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue;
   if(FAILED(dev->CreateCommandQueue(&q,IID_PPV_ARGS(queue.GetAddressOf()))))continue;
   device_=dev;queue_=queue;return true;
  }return false;
 }
 void stop(){queue_.Reset();device_.Reset();}
 bool active()const{return device_.Get()!=nullptr&&queue_.Get()!=nullptr;}
 bool register_with(EngineServices& services,bool supported){
  return services.graphics().add(Backend::DirectX12,[supported]{return supported;},[this]{return start();},[this]{stop();});
 }
};
}
