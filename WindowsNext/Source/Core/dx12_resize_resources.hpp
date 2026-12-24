#pragma once
#include <d3d12.h>
#include "dx12_failure.hpp"
#include <wrl/client.h>
namespace mtb {
inline D3D12_RESOURCE_DESC dx12_resize_texture(UINT w,UINT h,bool output=false){
 D3D12_RESOURCE_DESC desc{};
 desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
 desc.Width=w;desc.Height=h;desc.DepthOrArraySize=1;desc.MipLevels=1;
 desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
 if(output)desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
 return desc;
}
class Dx12ResizeResources {
 using Resource=Microsoft::WRL::ComPtr<ID3D12Resource>;
 Resource input_,output_;
 Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> heap_;
 UINT stride_=0;
public:
 bool start(ID3D12Device* d,UINT w,UINT h,UINT dw,UINT dh,ai::v2::gpu::Fault* fault=nullptr){
  if(!d||!w||!h||!dw||!dh||w>16384||h>16384||dw>16384||dh>16384)return false;
#ifdef MTB_DX12_TEST_STATUS
  if(dx12_failed(MTB_DX12_TEST_STATUS(Resources),fault))return false;
#endif
  D3D12_FEATURE_DATA_FORMAT_SUPPORT support{DXGI_FORMAT_R8G8B8A8_UNORM};
  if(dx12_failed(d->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT,&support,sizeof(support)),fault)||!(support.Support1&D3D12_FORMAT_SUPPORT1_SHADER_LOAD)||!(support.Support2&D3D12_FORMAT_SUPPORT2_UAV_TYPED_STORE))return false;
  D3D12_HEAP_PROPERTIES props{};props.Type=D3D12_HEAP_TYPE_DEFAULT;props.CreationNodeMask=props.VisibleNodeMask=1;
  auto desc=dx12_resize_texture(w,h);
  Resource input,output;
  if(dx12_failed(d->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&input)),fault))return false;
  desc=dx12_resize_texture(dw,dh,true);
  if(dx12_failed(d->CreateCommittedResource(&props,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,nullptr,IID_PPV_ARGS(&output)),fault))return false;
  D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;hd.NumDescriptors=2;hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
  Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> heap;
  if(dx12_failed(d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(&heap)),fault))return false;
  UINT stride=d->GetDescriptorHandleIncrementSize(hd.Type);
  auto handle=heap->GetCPUDescriptorHandleForHeapStart();
  D3D12_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=desc.Format;srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;srv.Texture2D.MipLevels=1;
  d->CreateShaderResourceView(input.Get(),&srv,handle);handle.ptr+=stride;
  D3D12_UNORDERED_ACCESS_VIEW_DESC uav{};uav.Format=desc.Format;uav.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;
  d->CreateUnorderedAccessView(output.Get(),nullptr,&uav,handle);
  input_=input;output_=output;heap_=heap;stride_=stride;return true;
 }
 ID3D12Resource* input()const{return input_.Get();}
 ID3D12Resource* output()const{return output_.Get();}
 ID3D12DescriptorHeap* heap()const{return heap_.Get();}
 D3D12_GPU_DESCRIPTOR_HANDLE srv()const{return heap_?heap_->GetGPUDescriptorHandleForHeapStart():D3D12_GPU_DESCRIPTOR_HANDLE{};}
 D3D12_GPU_DESCRIPTOR_HANDLE uav()const{auto h=srv();if(heap_)h.ptr+=stride_;return h;}
};
}
