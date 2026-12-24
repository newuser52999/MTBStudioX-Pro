#pragma once
#include "dx12_sprite_buffer.hpp"
#include "dx12_device.hpp"
#include "intelligence/gpu_experiment.hpp"
#include <chrono>

namespace mtb::sprites {
// Exercise the actual editor upload heap, including shrinking and growing
// the view. No project sprites or user timing history enter this study.
inline ai::v2::gpu::VertexTrial measure_vertices(Dx12Device& d,bool stream_first,
                                                const std::atomic<bool>& stop){
 using Microsoft::WRL::ComPtr;
 using Clock=std::chrono::steady_clock;
 ai::v2::gpu::VertexTrial result;
 ai::v2::gpu::Fault fault=ai::v2::gpu::Fault::None;
 auto failed=[&](HRESULT hr){
  if(!dx12_failed(hr,&fault))return false;
  result.allocation_failed=fault==ai::v2::gpu::Fault::Allocation;
  return true;
 };
 if(stop||!d.active())return result;
 auto* device=d.device();
 ComPtr<ID3D12CommandAllocator> allocator;
 ComPtr<ID3D12GraphicsCommandList> list;
 ComPtr<ID3D12Fence> fence;
 ComPtr<ID3D12Resource> readback;
 D3D12_HEAP_PROPERTIES heap{};
 heap.Type=D3D12_HEAP_TYPE_READBACK;
 heap.CreationNodeMask=heap.VisibleNodeMask=1;
 D3D12_RESOURCE_DESC desc{};
 desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
 desc.Width=live_vertices*sizeof(Vertex);
 desc.Height=desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
 desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
 if(failed(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&allocator)))||
    failed(device->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(&list)))||
    failed(list->Close())||failed(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence)))||
    failed(device->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
        D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&readback))))return result;

 Dx12SpriteBuffer retained;
 result.reserve=same_vertex_allocation(device);
 // Exercise growth from the smallest possible sprite when the allocator
 // can reserve the full verified range for the same committed size.
 const unsigned counts[]={result.reserve?1u:64u,64,2,32,64,1,16,64};
 const auto upload=result.reserve?upload_reserved_vertices:upload_vertices;
 for(unsigned n=0;n<8;++n){
  VertexBatch batch;
  for(unsigned j=0;j<counts[n]*6;++j)
   batch.vertices.push_back({float(j%32)/32.f,float(n)/8.f,float(j%8)/8.f,float(n+j)/512.f});
  const auto bytes=UINT(batch.vertices.size()*sizeof(Vertex));
  for(unsigned pass=0;pass<2;++pass){
   if(stop||!d.active())return {};
   const bool reuse=bool((n+pass)%2)!=stream_first;
   batch.vertices.front().u=float(pass+2*n)/16.f; // detect stale readback too
   Dx12SpriteBuffer fresh;
   auto& out=reuse?retained:fresh;
   const auto start=Clock::now();
   const bool ok=reuse&&n?write_vertices_after_fence(batch,out,&fault):upload(device,batch,out,&fault);
   const double us=std::chrono::duration<double,std::micro>(Clock::now()-start).count();
   if(!ok||out.view.SizeInBytes!=bytes||out.view.StrideInBytes!=sizeof(Vertex)){
    result.allocation_failed=fault==ai::v2::gpu::Fault::Allocation;
    result.failed=reuse&&n&&!result.allocation_failed;
    return result;
   }
   if(failed(allocator->Reset())||failed(list->Reset(allocator.Get(),nullptr)))return result;
   list->CopyBufferRegion(readback.Get(),0,out.resource.Get(),0,bytes);
   if(failed(list->Close()))return result;
   ID3D12CommandList* work[]={list.Get()};
   d.queue()->ExecuteCommandLists(1,work);
   const UINT64 signal=result.verified+1;
   if(FAILED(d.queue()->Signal(fence.Get(),signal)))return {};
   if(FAILED(fence->SetEventOnCompletion(signal,nullptr)))
    while(fence->GetCompletedValue()<signal&&d.active())Sleep(1);
   if(fence->GetCompletedValue()!=signal||!d.active())return {};
   D3D12_RANGE read{0,bytes},written{0,0};
   void* data=nullptr;
   if(failed(readback->Map(0,&read,&data)))return result;
   const bool exact=std::memcmp(data,batch.vertices.data(),bytes)==0;
   readback->Unmap(0,&written);
   if(!exact){result.failed=true;return result;}
   ++result.verified;
   if(n)(reuse?result.stream:result.fresh).elapsed[n-1]=us;
  }
 }
 return result;
}
}
