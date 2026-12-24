#pragma once
#include "dx12_device.hpp"
#include "dx12_failure.hpp"

namespace mtb {
// GPU queue timestamps bracket the compute dispatch. Upload, readback,
// allocation, model inference and CPU waiting are outside this interval.
class DispatchClock {
 Microsoft::WRL::ComPtr<ID3D12QueryHeap> queries_;
 Microsoft::WRL::ComPtr<ID3D12Resource> results_;
 UINT64 frequency_=0;
public:
 bool start(Dx12Device& device,ai::v2::gpu::Fault* failure=nullptr){
#ifdef MTB_DX12_TEST_STATUS
  if(dx12_failed(MTB_DX12_TEST_STATUS(Timing),failure))return false;
#endif
  if(dx12_failed(device.queue()->GetTimestampFrequency(&frequency_),failure)||!frequency_)return false;
  D3D12_QUERY_HEAP_DESC q{};
  q.Type=D3D12_QUERY_HEAP_TYPE_TIMESTAMP;q.Count=2;
  D3D12_HEAP_PROPERTIES heap{};
  heap.Type=D3D12_HEAP_TYPE_READBACK;heap.CreationNodeMask=heap.VisibleNodeMask=1;
  D3D12_RESOURCE_DESC desc{};
  desc.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;desc.Width=2*sizeof(UINT64);
  desc.Height=desc.DepthOrArraySize=desc.MipLevels=desc.SampleDesc.Count=1;
  desc.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  return !dx12_failed(device.device()->CreateQueryHeap(&q,IID_PPV_ARGS(&queries_)),failure)&&
         !dx12_failed(device.device()->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
            D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(&results_)),failure);
 }
 void begin(ID3D12GraphicsCommandList* list)const{
  list->EndQuery(queries_.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0);
 }
 void end(ID3D12GraphicsCommandList* list)const{
  list->EndQuery(queries_.Get(),D3D12_QUERY_TYPE_TIMESTAMP,1);
  list->ResolveQueryData(queries_.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,2,results_.Get(),0);
 }
 double microseconds(ai::v2::gpu::Fault* failure=nullptr)const{
  if(!results_||!frequency_)return 0;
#ifdef MTB_DX12_TEST_STATUS
  if(dx12_failed(MTB_DX12_TEST_STATUS(TimingMap),failure))return 0;
#endif
  void* raw=nullptr;
  D3D12_RANGE read{0,2*sizeof(UINT64)},written{0,0};
  if(dx12_failed(results_->Map(0,&read,&raw),failure))return 0;
  auto t=static_cast<const UINT64*>(raw);
  const double elapsed=t&&t[1]>t[0]&&t[1]!=UINT64_MAX?double(t[1]-t[0])*1e6/double(frequency_):0.0;
  results_->Unmap(0,&written);
  return elapsed;
 }
};
}
