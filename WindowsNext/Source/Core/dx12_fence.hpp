#pragma once
#include "dx12_device.hpp"
#include <limits>
namespace mtb {
class Dx12Fence {
 Microsoft::WRL::ComPtr<ID3D12Fence> fence_;
 HANDLE event_=nullptr;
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
  if(!event_){fence_.Reset();return false;}value_=0;return true;
 }
 bool wait_idle(Dx12Device& d,DWORD timeout=5000){
  if(!fence_||!event_||!d.active()||value_>=std::numeric_limits<UINT64>::max()-1)return false;
  const auto next=++value_;
  if(FAILED(d.queue()->Signal(fence_.Get(),next)))return false;
  auto completed=fence_->GetCompletedValue();
  if(completed==std::numeric_limits<UINT64>::max())return false;
  if(completed>=next)return true;
  if(FAILED(fence_->SetEventOnCompletion(next,event_)))return false;
  if(WaitForSingleObject(event_,timeout)!=WAIT_OBJECT_0)return false;
  completed=fence_->GetCompletedValue();
  return completed!=std::numeric_limits<UINT64>::max()&&completed>=next;
 }
 // Signal the next value without waiting; returns it, or 0 if refused.
 // Hand the value to FenceRetirementQueue::note_signalled.
 UINT64 signal(Dx12Device& d){
  if(!fence_||!d.active()||value_>=std::numeric_limits<UINT64>::max()-1)return 0;
  const auto next=value_+1;
  if(FAILED(d.queue()->Signal(fence_.Get(),next)))return 0;
  value_=next;return next;
 }
 UINT64 last_signalled()const{return value_;}
 // UINT64_MAX once the device has been removed.
 UINT64 completed_value()const{return fence_?fence_->GetCompletedValue():0;}
 void stop(){fence_.Reset();if(event_){CloseHandle(event_);event_=nullptr;}value_=0;}
};
}
