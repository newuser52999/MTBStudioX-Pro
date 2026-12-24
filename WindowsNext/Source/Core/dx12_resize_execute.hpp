#pragma once
#include "dx12_device.hpp"
#include "intelligence/gpu_fault.hpp"
#include "dx12_dispatch_clock.hpp"
#include "dx12_resize_pipeline.hpp"
#include "dx12_resize_resources.hpp"
#include "dx12_resize_transfer.hpp"

namespace mtb {
// A single synchronous working set. Only the owner of a completed submission
// may reset it. The previous source and destination are never used as results.
class Dx12ResizeSession {
 using Fault=ai::v2::gpu::Fault;
 using Pixels=std::vector<std::uint8_t>;
 Dx12ResizeResources resources_;
 Dx12ResizeTransfer transfer_;
 Microsoft::WRL::ComPtr<ID3D12Device> device_;
 Microsoft::WRL::ComPtr<ID3D12CommandAllocator> alloc_;
 Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> list_;
 Microsoft::WRL::ComPtr<ID3D12Fence> fence_;
 unsigned w_=0,h_=0,dw_=0,dh_=0;
 UINT64 completed_=0;
 bool ready_=false;

 static void transition(ID3D12GraphicsCommandList* list,ID3D12Resource* r,
                        D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after){
  D3D12_RESOURCE_BARRIER b{};
  b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
  b.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,before,after};
  list->ResourceBarrier(1,&b);
 }
 bool create(Dx12Device& d,const Pixels& src,unsigned w,unsigned h,unsigned dw,unsigned dh,Fault* failure){
  device_=d.device();
  w_=w;h_=h;dw_=dw;dh_=dh;
  return resources_.start(device_.Get(),w,h,dw,dh,failure)&&
   transfer_.start(device_.Get(),resources_.input(),resources_.output(),src,true,failure)&&
   !dx12_failed(device_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&alloc_)),failure)&&
   !dx12_failed(device_->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,alloc_.Get(),nullptr,IID_PPV_ARGS(&list_)),failure)&&
   !dx12_failed(device_->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&fence_)),failure);
 }
public:
 static bool cacheable(unsigned w,unsigned h,unsigned dw,unsigned dh){
  if(!w||!h||!dw||!dh||w>16384||h>16384||dw>16384||dh>16384)return false;
  // Padded upload and readback plus both textures. Leave room for heap
  // alignment and metadata. Larger jobs still use one-shot resources.
  const auto bytes=[](unsigned x,unsigned y){
   return std::uint64_t(y)*(x*4+((x*4+255)&~255u));
  };
  return bytes(w,h)+bytes(dw,dh)<=60ull*1024*1024;
 }
 bool matches(const Dx12Device& d,unsigned w,unsigned h,unsigned dw,unsigned dh)const{
  return ready_&&device_.Get()==d.device()&&d.active()&&w==w_&&h==h_&&dw==dw_&&dh==dh_&&
         fence_->GetCompletedValue()==completed_;
 }
 bool run(Dx12Device& d,const Dx12ResizePipeline& pipeline,const Pixels& src,
          unsigned w,unsigned h,unsigned dw,unsigned dh,Pixels& dst,double* dispatch_us=nullptr,
          Fault* failure=nullptr,bool* hit=nullptr){
  if(hit)*hit=false;
  if(failure)*failure=Fault::None;
  if(dispatch_us)*dispatch_us=0;
  if(!d.active()||!pipeline.pipeline()||!w||!h||!dw||!dh||w>16384||h>16384||
     dw>16384||dh>16384||src.size()!=std::size_t(w)*h*4)return false;
  const bool reuse=matches(d,w,h,dw,dh);
  ready_=false;
  if(!reuse){
   if(failure)*failure=Fault::Setup;
   if(device_)*this=Dx12ResizeSession{};
#ifdef MTB_DX12_TEST_ALLOCATION
   // Only the native diagnostic can reject a synthetic working set.
   if(!MTB_DX12_TEST_ALLOCATION(w,h,dw,dh)){if(failure)*failure=Fault::Allocation;return false;}
#endif
   if(!create(d,src,w,h,dw,dh,failure))return false;
  }else{
   if(failure)*failure=Fault::Dispatch;
   if(!transfer_.write(src,failure)||dx12_failed(alloc_->Reset(),failure)||
      dx12_failed(list_->Reset(alloc_.Get(),nullptr),failure))return false;
   transition(list_.Get(),resources_.input(),D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,
              D3D12_RESOURCE_STATE_COPY_DEST);
   transition(list_.Get(),resources_.output(),D3D12_RESOURCE_STATE_COPY_SOURCE,
              D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
  }
  if(failure)*failure=Fault::Dispatch;
  if(!transfer_.record_upload(list_.Get(),resources_.input()))return false;
  transition(list_.Get(),resources_.input(),D3D12_RESOURCE_STATE_COPY_DEST,
             D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
  DispatchClock clock;
  // Missing timestamp support only invalidates the timing. An actual
  // allocation failure, even in an optional query, stops the whole study.
  auto timing_failed=[&]{
   if(failure)*failure=Fault::Allocation;
   return false;
  };
  Fault timing=Fault::None;
  const bool timed=dispatch_us&&clock.start(d,&timing);
  if(timing==Fault::Allocation)return timing_failed();
  if(timed)clock.begin(list_.Get());
  if(!pipeline.record(list_.Get(),resources_.heap(),resources_.srv(),resources_.uav(),w,h,dw,dh))return false;
  if(timed)clock.end(list_.Get());
  transition(list_.Get(),resources_.output(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,
             D3D12_RESOURCE_STATE_COPY_SOURCE);
  if(!transfer_.record_readback(list_.Get(),resources_.output())||dx12_failed(list_->Close(),failure))return false;
  ID3D12CommandList* lists[]={list_.Get()};
  d.queue()->ExecuteCommandLists(1,lists);
  const UINT64 signal=completed_+1;
  if(FAILED(d.queue()->Signal(fence_.Get(),signal)))return false;
  // A null event blocks until completion. If event registration fails,
  // keep resources alive while work is outstanding on a healthy device.
  if(FAILED(fence_->SetEventOnCompletion(signal,nullptr)))
   while(fence_->GetCompletedValue()<signal&&d.active())Sleep(1);
  if(fence_->GetCompletedValue()!=signal||!d.active())return false;
  completed_=signal;
  if(timed){
   *dispatch_us=clock.microseconds(&timing);
   if(timing==Fault::Allocation)return timing_failed();
  }
  if(!transfer_.read(dst,failure))return false;
  ready_=true;
  if(hit)*hit=reuse;
  if(failure)*failure=Fault::None;
  return true;
 }
};

inline bool execute_dx12_resize(Dx12Device& d,const Dx12ResizePipeline& p,
 const std::vector<std::uint8_t>& src,unsigned w,unsigned h,unsigned dw,unsigned dh,
 std::vector<std::uint8_t>& dst,double* dispatch_us=nullptr,ai::v2::gpu::Fault* failure=nullptr){
 Dx12ResizeSession once;
 return once.run(d,p,src,w,h,dw,dh,dst,dispatch_us,failure);
}
}
