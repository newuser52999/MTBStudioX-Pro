#pragma once
#include "sprite_vertex_batch.hpp"
#include <d3d12.h>
#include "dx12_failure.hpp"
#include <wrl/client.h>
#include <cstring>
#include <utility>
namespace mtb::sprites {
inline constexpr UINT live_vertices=64*6;
// Caller retains this allocation until the submission fence completes.
// A retained mapping and its resource always move and retire together.
struct Dx12SpriteBuffer {
 Microsoft::WRL::ComPtr<ID3D12Resource> resource;
 D3D12_VERTEX_BUFFER_VIEW view{};
 UINT capacity=0;
 Dx12SpriteBuffer()=default;
 Dx12SpriteBuffer(const Dx12SpriteBuffer&)=delete;
 Dx12SpriteBuffer& operator=(const Dx12SpriteBuffer&)=delete;
 Dx12SpriteBuffer(Dx12SpriteBuffer&& other)noexcept{swap(other);}
 Dx12SpriteBuffer& operator=(Dx12SpriteBuffer&& other)noexcept{
  Dx12SpriteBuffer next(std::move(other));
  swap(next);
  return *this;
 }
 ~Dx12SpriteBuffer(){if(mapped_)resource->Unmap(0,nullptr);}
 bool mapped()const{return mapped_!=nullptr;}

 // Fresh allocations use the baseline Map/Unmap path. Only a bounded
 // streaming rewrite opts into a persistent, write-only upload mapping.
 bool write_after_fence(const VertexBatch& batch,ai::v2::gpu::Fault* fault,bool stream){
  if(!resource||batch.vertices.empty()||batch.vertices.size()>capacity/sizeof(Vertex))return false;
  const auto bytes=static_cast<UINT>(batch.vertices.size()*sizeof(Vertex));
  void* address=mapped_;
  if(!address){
   D3D12_RANGE read{0,0};
#ifdef MTB_DX12_TEST_STATUS
   if(dx12_failed(MTB_DX12_TEST_STATUS(VertexMap),fault))return false;
#endif
   if(dx12_failed(resource->Map(0,&read,&address),fault))return false;
   if(stream&&capacity<=live_vertices*sizeof(Vertex))mapped_=address;
  }
  // Upload memory may be write-combined. Never read it to compare frames.
  std::memcpy(address,batch.vertices.data(),bytes);
  if(!mapped_){
   D3D12_RANGE written{0,bytes};
   resource->Unmap(0,&written);
  }
  view={resource->GetGPUVirtualAddress(),bytes,static_cast<UINT>(sizeof(Vertex))};
  return true;
 }
private:
 void* mapped_=nullptr;
 void swap(Dx12SpriteBuffer& other)noexcept{
  resource.Swap(other.resource);
  std::swap(view,other.view);
  std::swap(capacity,other.capacity);
  std::swap(mapped_,other.mapped_);
 }
};
inline bool write_vertices_after_fence(const VertexBatch& batch,Dx12SpriteBuffer& out,
                                      ai::v2::gpu::Fault* fault=nullptr){
 return out.write_after_fence(batch,fault,true);
}
inline D3D12_RESOURCE_DESC vertex_description(UINT bytes){
 D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;desc.Width=bytes;desc.Height=1;desc.DepthOrArraySize=1;desc.MipLevels=1;desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
 return desc;
}
// Ask once during the device study. Never increase a committed allocation
// to keep room for a growing batch. Unknown and invalid sizes opt out.
inline bool same_vertex_allocation(ID3D12Device* device){
 if(!device)return false;
 const auto single_sprite=vertex_description(6*sizeof(Vertex));
 const auto full_batch=vertex_description(live_vertices*sizeof(Vertex));
 const auto a=device->GetResourceAllocationInfo(0,1,&single_sprite);
 const auto b=device->GetResourceAllocationInfo(0,1,&full_batch);
 return a.SizeInBytes>=full_batch.Width&&a.SizeInBytes!=(std::numeric_limits<UINT64>::max)()&&
        a.SizeInBytes==b.SizeInBytes&&a.Alignment==b.Alignment&&a.Alignment;
}
inline bool allocate_vertices(ID3D12Device* device,const VertexBatch& batch,Dx12SpriteBuffer& output,
                              ai::v2::gpu::Fault* fault,bool reserve){
 if(!device||batch.vertices.empty()||batch.vertices.size()>(std::numeric_limits<UINT>::max)()/sizeof(Vertex))return false;
 const auto count=batch.vertices.size();
 const auto bytes=static_cast<UINT>((reserve&&count<=live_vertices?live_vertices:count)*sizeof(Vertex));
 D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_UPLOAD;heap.CreationNodeMask=1;heap.VisibleNodeMask=1;
 const auto desc=vertex_description(bytes);
 Dx12SpriteBuffer next;
 if(dx12_failed(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(next.resource.GetAddressOf())),fault))return false;
 next.capacity=bytes;
 if(!next.write_after_fence(batch,fault,false))return false;
 output=std::move(next);return true;
}
inline bool upload_vertices(ID3D12Device* device,const VertexBatch& batch,Dx12SpriteBuffer& output,
                            ai::v2::gpu::Fault* fault=nullptr){
 return allocate_vertices(device,batch,output,fault,false);
}
inline bool upload_reserved_vertices(ID3D12Device* device,const VertexBatch& batch,Dx12SpriteBuffer& output,
                                     ai::v2::gpu::Fault* fault){
 return allocate_vertices(device,batch,output,fault,true);
}
}
