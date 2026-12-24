#pragma once
#include "dx12_device.hpp"
#include "intelligence/gpu_fault.hpp"
#include "dx12_dispatch_clock.hpp"
#include "dx12_resize_pipeline.hpp"
#include "dx12_resize_resources.hpp"
#include "dx12_resize_transfer.hpp"
namespace mtb {
inline bool execute_dx12_resize(Dx12Device& d,const Dx12ResizePipeline& p,const std::vector<std::uint8_t>& src,unsigned w,unsigned h,unsigned dw,unsigned dh,std::vector<std::uint8_t>& dst,double* dispatch_us=nullptr,ai::v2::gpu::Fault* failure=nullptr){
 using Fault=ai::v2::gpu::Fault;
 if(failure)*failure=Fault::None;
 if(dispatch_us)*dispatch_us=0;
 if(!d.active()||!p.pipeline()||!w||!h||!dw||!dh||w>16384||h>16384||dw>16384||dh>16384||src.size()!=std::size_t(w)*h*4)return false;
 if(failure)*failure=Fault::Allocation;
 Dx12ResizeResources resources;
 Dx12ResizeTransfer transfer;
 if(!resources.start(d.device(),w,h,dw,dh)||!transfer.start(d.device(),resources.input(),resources.output(),src))return false;
 Microsoft::WRL::ComPtr<ID3D12CommandAllocator> alloc;
 Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> list;
 Microsoft::WRL::ComPtr<ID3D12Fence> fence;
 if(FAILED(d.device()->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&alloc)))||
 FAILED(d.device()->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc.Get(),nullptr,IID_PPV_ARGS(&list)))||
 FAILED(d.device()->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence))))return false;
 if(failure)*failure=Fault::Dispatch;
 auto transition=[&](ID3D12Resource* r,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after){
  D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;b.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,before,after};list->ResourceBarrier(1,&b);
 };
 if(!transfer.record_upload(list.Get(),resources.input()))return false;
 transition(resources.input(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
 DispatchClock clock;
 const bool timed=dispatch_us&&clock.start(d);
 if(timed)clock.begin(list.Get());
 if(!p.record(list.Get(),resources.heap(),resources.srv(),resources.uav(),w,h,dw,dh))return false;
 if(timed)clock.end(list.Get());
 transition(resources.output(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);
 if(!transfer.record_readback(list.Get(),resources.output())||FAILED(list->Close()))return false;
 // Synchronous baseline: do not release in-flight resources on a timeout.
 ID3D12CommandList* lists[]={list.Get()};
 d.queue()->ExecuteCommandLists(1,lists);
 if(FAILED(d.queue()->Signal(fence.Get(),1)))return false;
 if(FAILED(fence->SetEventOnCompletion(1,nullptr)))return false;
 if(fence->GetCompletedValue()!=1||FAILED(d.device()->GetDeviceRemovedReason()))return false;
 if(timed)*dispatch_us=clock.microseconds();
 if(!transfer.read(dst))return false;
 if(failure)*failure=Fault::None;
 return true;
}
}
