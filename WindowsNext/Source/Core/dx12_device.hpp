#pragma once
#include "engine_services.hpp"
#include "intelligence/radeon_uma.hpp"
#include <windows.h>
#include <dxgi1_4.h>
#include <d3d12.h>
#include <wrl/client.h>
namespace mtb {
class Dx12Device {
 Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter_;
 Microsoft::WRL::ComPtr<IDXGIAdapter3> memory_adapter_;
 Microsoft::WRL::ComPtr<ID3D12Device> device_;
 Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue_;
public:
 bool start_warp(){
  if(device_)return false;
  Microsoft::WRL::ComPtr<IDXGIFactory4> factory;
  Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
  Microsoft::WRL::ComPtr<ID3D12Device> device;
  Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue;
  if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))||FAILED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter)))||FAILED(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(&device))))return false;
  D3D12_COMMAND_QUEUE_DESC q{};q.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
  if(FAILED(device->CreateCommandQueue(&q,IID_PPV_ARGS(&queue))))return false;
  if(FAILED(adapter.As(&adapter_)))return false;
  device_=device;queue_=queue;return true;
 }
 bool start(){
  if(device_)return active();
  Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
  if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))return false;
  // The packaged hardware diagnostic can explicitly target an integrated
  // Radeon on hybrid systems. Normal editor launches keep DXGI ordering.
  wchar_t option[2]{};
  const bool require_890m=GetEnvironmentVariableW(L"MTB_DX12_REQUIRE_RADEON_890M",option,2)==1&&option[0]==L'1';
  for(UINT i=0;;++i){
   Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
   if(FAILED(factory->EnumAdapters1(i,adapter.GetAddressOf())))break;
   DXGI_ADAPTER_DESC1 desc{};
   if(FAILED(adapter->GetDesc1(&desc))||!desc.VendorId||!desc.DeviceId||desc.VendorId==0x1414||(desc.Flags&(DXGI_ADAPTER_FLAG_SOFTWARE|DXGI_ADAPTER_FLAG_REMOTE)))continue;
   if(require_890m&&desc.VendorId!=0x1002)continue;
   Microsoft::WRL::ComPtr<ID3D12Device> candidate;
   if(FAILED(D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(candidate.GetAddressOf()))))continue;
   if(require_890m){
    D3D12_FEATURE_DATA_ARCHITECTURE arch{};
    if(FAILED(candidate->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE,&arch,sizeof(arch)))||
       !ai::v2::gpu::radeon_890m(desc.VendorId,desc.DeviceId,true,arch.UMA!=FALSE,desc.Description))continue;
   }
   D3D12_COMMAND_QUEUE_DESC q{};q.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
   Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue;
   if(FAILED(candidate->CreateCommandQueue(&q,IID_PPV_ARGS(queue.GetAddressOf()))))continue;
   adapter_=adapter;adapter.As(&memory_adapter_);device_=candidate;queue_=queue;return true;
  }return false;
 }
 // Create an independent command stream on the same adapter and device.
 // Never change the preview queue or transfer its outstanding resources.
 HRESULT create_study_context(Dx12Device& worker)const{
  if(!active()||worker.device_)return E_INVALIDARG;
#ifdef MTB_DX12_TEST_STATUS
  const auto simulated=MTB_DX12_TEST_STATUS(StudyQueue);
  if(FAILED(simulated))return simulated;
#endif
  D3D12_COMMAND_QUEUE_DESC desc{};
  desc.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
  Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue;
  const auto status=device_->CreateCommandQueue(&desc,IID_PPV_ARGS(&queue));
  if(FAILED(status))return status;
  worker=*this;
  worker.queue_=std::move(queue);
  return S_OK;
 }
 void stop(){queue_.Reset();device_.Reset();memory_adapter_.Reset();adapter_.Reset();}
 bool describe(DXGI_ADAPTER_DESC1& desc,LARGE_INTEGER& driver)const{
  if(!active()||!adapter_||FAILED(adapter_->GetDesc1(&desc)))return false;
  const auto luid=device_->GetAdapterLuid();
  if(desc.AdapterLuid.LowPart!=luid.LowPart||desc.AdapterLuid.HighPart!=luid.HighPart)return false;
  if(FAILED(adapter_->CheckInterfaceSupport(__uuidof(IDXGIDevice),&driver)))driver.QuadPart=0;
  return true;
 }
 bool memory(DXGI_MEMORY_SEGMENT_GROUP group,DXGI_QUERY_VIDEO_MEMORY_INFO& info)const{return memory_adapter_&&SUCCEEDED(memory_adapter_->QueryVideoMemoryInfo(0,group,&info));}
 ID3D12Device* device()const{return device_.Get();}
 ID3D12CommandQueue* queue()const{return queue_.Get();}
 HRESULT health()const{return device_?device_->GetDeviceRemovedReason():E_POINTER;}
 bool active()const{return device_.Get()!=nullptr&&queue_.Get()!=nullptr&&SUCCEEDED(health());}
};
inline bool register_dx12(EngineServices& services,Dx12Device& device,bool supported){
 return services.graphics().add(Backend::DirectX12,[supported]{return supported;},[&device]{return device.start();},[&device]{device.stop();});
}
}
