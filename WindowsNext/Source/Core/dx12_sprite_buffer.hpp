#pragma once
#include "sprite_vertex_batch.hpp"
#include <d3d12.h>
#include "dx12_failure.hpp"
#include <wrl/client.h>
#include <cstring>
namespace mtb::sprites {
// Caller retains this allocation until the submission fence completes.
struct Dx12SpriteBuffer {
 Microsoft::WRL::ComPtr<ID3D12Resource> resource;
 D3D12_VERTEX_BUFFER_VIEW view{};
 UINT capacity=0;
};
// Only after the former draw has completed, or before first submission.
// The view always covers this frame's vertices, even when the buffer shrinks.
inline bool write_vertices_after_fence(const VertexBatch& batch,Dx12SpriteBuffer& out,
                                      ai::v2::gpu::Fault* fault=nullptr){
 if(!out.resource||batch.vertices.empty()||batch.vertices.size()>(std::numeric_limits<UINT>::max)()/sizeof(Vertex))return false;
 const auto bytes=static_cast<UINT>(batch.vertices.size()*sizeof(Vertex));
 if(out.capacity<bytes)return false;
 void* mapped=nullptr;
 D3D12_RANGE read{0,0};
 if(dx12_failed(out.resource->Map(0,&read,&mapped),fault))return false;
 std::memcpy(mapped,batch.vertices.data(),bytes);
 D3D12_RANGE written{0,bytes};
 out.resource->Unmap(0,&written);
 out.view={out.resource->GetGPUVirtualAddress(),bytes,static_cast<UINT>(sizeof(Vertex))};
 return true;
}
inline bool upload_vertices(ID3D12Device* device,const VertexBatch& batch,Dx12SpriteBuffer& output,
                            ai::v2::gpu::Fault* fault=nullptr){
 if(!device||batch.vertices.empty()||batch.vertices.size()>(std::numeric_limits<UINT>::max)()/sizeof(Vertex))return false;
 const auto bytes=static_cast<UINT>(batch.vertices.size()*sizeof(Vertex));
 D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_UPLOAD;heap.CreationNodeMask=1;heap.VisibleNodeMask=1;
 D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;desc.Width=bytes;desc.Height=1;desc.DepthOrArraySize=1;desc.MipLevels=1;desc.SampleDesc.Count=1;desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
 Dx12SpriteBuffer next;
 if(dx12_failed(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,D3D12_RESOURCE_STATE_GENERIC_READ,nullptr,IID_PPV_ARGS(next.resource.GetAddressOf())),fault))return false;
 next.capacity=bytes;
 if(!write_vertices_after_fence(batch,next,fault))return false;
 output=std::move(next);return true;
}
}
