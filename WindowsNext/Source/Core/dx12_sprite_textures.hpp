#pragma once
#include <d3d12.h>
#include "dx12_failure.hpp"
#include <wrl/client.h>
#include <vector>
#include <cstdint>
namespace mtb::sprites {
class Dx12SpriteTextures {
 Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> heap_;
 std::vector<Microsoft::WRL::ComPtr<ID3D12Resource>> resources_;
 UINT stride_=0;
public:
 bool start(ID3D12Device* device,UINT capacity,ai::v2::gpu::Fault* fault=nullptr){
  if(!device||!capacity||capacity>65536||heap_)return false;
  D3D12_DESCRIPTOR_HEAP_DESC d{};d.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;d.NumDescriptors=capacity;d.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
  if(dx12_failed(device->CreateDescriptorHeap(&d,IID_PPV_ARGS(heap_.GetAddressOf())),fault))return false;
  stride_=device->GetDescriptorHandleIncrementSize(d.Type);resources_.resize(capacity);return true;
 }
 bool bind(ID3D12Device* device,UINT slot,ID3D12Resource* texture){
  if(!device||!heap_||slot>=resources_.size()||!texture||resources_[slot])return false;
  auto d=texture->GetDesc();
  if(d.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D||d.DepthOrArraySize!=1||d.SampleDesc.Count!=1||d.Format!=DXGI_FORMAT_R8G8B8A8_UNORM||(d.Flags&D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE))return false;
  Microsoft::WRL::ComPtr<ID3D12Device> owner,heapOwner;
  if(FAILED(texture->GetDevice(IID_PPV_ARGS(owner.GetAddressOf())))||FAILED(heap_->GetDevice(IID_PPV_ARGS(heapOwner.GetAddressOf())))||owner.Get()!=device||heapOwner.Get()!=device)return false;
  D3D12_SHADER_RESOURCE_VIEW_DESC srv{};srv.Format=d.Format;srv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;srv.Texture2D.MipLevels=d.MipLevels;
  auto h=heap_->GetCPUDescriptorHandleForHeapStart();h.ptr+=static_cast<SIZE_T>(slot)*stride_;
  device->CreateShaderResourceView(texture,&srv,h);resources_[slot]=texture;return true;
 }
 // Only after all GPU references to this descriptor have completed.
 bool release_after_fence(UINT slot){if(slot>=resources_.size()||!resources_[slot])return false;resources_[slot].Reset();return true;}
 ID3D12DescriptorHeap* heap()const{return heap_.Get();}
 bool handle(UINT slot,D3D12_GPU_DESCRIPTOR_HANDLE& out)const{
  if(!heap_||slot>=resources_.size()||!resources_[slot])return false;
  out=heap_->GetGPUDescriptorHandleForHeapStart();out.ptr+=static_cast<UINT64>(slot)*stride_;return true;
 }
};
}
