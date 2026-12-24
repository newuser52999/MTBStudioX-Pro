#pragma once
#include "dx12_device.hpp"
#include <limits>
namespace mtb {
class Dx12Fence {
 Microsoft::WRL::ComPtr<ID3D12Fence> fence_;
 Microsoft::WRL::ComPtr<ID3D12CommandQueue> queue_;
 HANDLE event_=nullptr;
 bool pending_=false;
 UINT64 value_=0;
public:
 Dx12Fence()=default;
 Dx12Fence(const Dx12Fence&)=delete;
 Dx12Fence& operator=(const Dx12Fence&)=delete;
 ~Dx12Fence(){stop();}
 bool start(Dx12Device& d){
  if(fence_||!d.active())return false;
  if(FAILED(d.device()->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(fence_.GetAddressOf()))))return false;
  event_=CreateEventW(nullptr,FALSE,FALSE,nullptr);
  if(!event_){fence_.Reset();return false;}queue_=d.queue();value_=0;return true;
 }
 bool owns(const Dx12Device& d)const{return queue_&&queue_.Get()==d.queue();}
 bool pending()const{return pending_;}
 // Only a confirmed signal on this queue can release a timed-out submission.
 // An event (including an old wakeup) is never itself proof of completion.
 bool take_completed(const Dx12Device& d){
  if(!pending_||!owns(d)||fence_->GetCompletedValue()!=value_||!d.active())return false;
  pending_=false;
  return true;
 }
 // A marker covers only work submitted before Signal. The viewport can
 // enqueue Present while that work finishes, but cannot reuse the allocator,
 // upload buffers or query results until this exact value has completed.
 bool signal(const Dx12Device& d){
  if(pending_||!fence_||!event_||!owns(d)||!d.active()||
     value_>=std::numeric_limits<UINT64>::max()-1)return false;
#ifdef MTB_DX12_TEST_STATUS
  if(FAILED(MTB_DX12_TEST_STATUS(QueueSignal)))return false;
#endif
  if(FAILED(queue_->Signal(fence_.Get(),++value_)))return false;
  pending_=true;
  return true;
 }
 bool wait_pending(const Dx12Device& d,DWORD timeout=5000){
  if(!pending_||!owns(d))return false;
  if(take_completed(d))return true;
  if(!d.active()||FAILED(fence_->SetEventOnCompletion(value_,event_)))return false;
#ifdef MTB_DX12_TEST_STATUS
  if(FAILED(MTB_DX12_TEST_STATUS(FenceWait)))timeout=0;
#endif
  const auto start=GetTickCount64();
  DWORD remaining=timeout;
  for(;;){
   const auto wait=WaitForSingleObject(event_,remaining);
   if(take_completed(d))return true;
   if(wait!=WAIT_OBJECT_0||!d.active())return false;
   const auto elapsed=GetTickCount64()-start;
   if(elapsed>=timeout)return false;
   remaining=timeout-static_cast<DWORD>(elapsed);
  }
 }
 bool wait_idle(const Dx12Device& d,DWORD timeout=5000){
  return signal(d)&&wait_pending(d,timeout);
 }
 void stop(){
  pending_=false;queue_.Reset();fence_.Reset();
  if(event_){CloseHandle(event_);event_=nullptr;}
  value_=0;
 }
};
}
