#pragma once
#include "sprite_vertex_batch.hpp"
#include <d3d12.h>
#include <wrl/client.h>
#include <cstring>
namespace mtb::sprites {
// Single owner. Only upload again after the previous submission fence completes.
// The resource retains its device. The view always describes just the live bytes.
struct Dx12SpriteBuffer {
 Microsoft::WRL::ComPtr<ID3D12Resource> resource;
 D3D12_VERTEX_BUFFER_VIEW view{};
 Dx12SpriteBuffer()=default;
 Dx12SpriteBuffer(Dx12SpriteBuffer&&)=default;
 Dx12SpriteBuffer& operator=(Dx12SpriteBuffer&&)=default;
};
inline bool upload_vertices(ID3D12Device* device,const VertexBatch& batch,Dx12SpriteBuffer& output){
 if(!device||batch.vertices.empty()||batch.vertices.size()>(std::numeric_limits<UINT>::max)()/sizeof(Vertex))return false;
 const auto bytes=static_cast<UINT>(batch.vertices.size()*sizeof(Vertex));
 Microsoft::WRL::ComPtr<ID3D12Resource> replacement;
 auto* target=output.resource.Get();
 if(target){
  Microsoft::WRL::ComPtr<ID3D12Device> owner;
  if(FAILED(target->GetDevice(IID_PPV_ARGS(owner.GetAddressOf()))))return false;
  if(owner.Get()!=device||target->GetDesc().Width<bytes)target=nullptr;
 }
 if(!target){
  D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_UPLOAD;heap.CreationNodeMask=1;heap.VisibleNodeMask=1;
  D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
  // Round up within the 64 KiB allocation granularity to absorb small changes.
  desc.Width=(UINT64(bytes)+65535)&~UINT64(65535);
  desc.Height=1;desc.DepthOrArraySize=1;desc.MipLevels=1;desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  if(FAILED(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(replacement.GetAddressOf()))))return false;
  target=replacement.Get();
 }
 void* mapped=nullptr;D3D12_RANGE read{0,0};
 if(FAILED(target->Map(0,&read,&mapped)))return false;
 std::memcpy(mapped,batch.vertices.data(),bytes);
 D3D12_RANGE written{0,bytes};target->Unmap(0,&written);
 if(replacement)output.resource=std::move(replacement);
 output.view={target->GetGPUVirtualAddress(),bytes,static_cast<UINT>(sizeof(Vertex))};
 return true;
}
}
