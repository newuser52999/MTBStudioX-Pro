#pragma once
#include "dx12_fence.hpp"
#include <functional>
#include <dxgi1_4.h>
#include <array>
#include <vector>
#include <cstring>
namespace mtb {
class Dx12Viewport {
 Microsoft::WRL::ComPtr<IDXGISwapChain3> chain_;
 std::array<Microsoft::WRL::ComPtr<ID3D12Resource>,2> buffers_;
 Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> rtv_;
 Microsoft::WRL::ComPtr<ID3D12CommandAllocator> allocator_;
 Microsoft::WRL::ComPtr<ID3D12GraphicsCommandList> list_;
 Dx12Fence fence_;
 Microsoft::WRL::ComPtr<ID3D12QueryHeap> timestamps_;
 Microsoft::WRL::ComPtr<ID3D12Resource> readback_;
 UINT64 frequency_=0;
 double gpu_ms_=-1;
 UINT stride_=0;
 bool failed_=false;
 Microsoft::WRL::ComPtr<ID3D12Resource> capture_;
 D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout_{};
 UINT64 capture_bytes_=0;
public:
 bool begin_capture(Dx12Device& d,UINT& width,UINT& height){
  if(!frame_ready()||capture_||!d.active())return false;
  auto desc=buffers_[0]->GetDesc();
  d.device()->GetCopyableFootprints(&desc,0,1,0,&layout_,nullptr,nullptr,&capture_bytes_);
  D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_READBACK;
  D3D12_RESOURCE_DESC buffer{};
  buffer.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
  buffer.Width=capture_bytes_;buffer.Height=1;buffer.DepthOrArraySize=1;
  buffer.MipLevels=1;buffer.SampleDesc.Count=1;buffer.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  width=layout_.Footprint.Width;height=layout_.Footprint.Height;
  return SUCCEEDED(d.device()->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&buffer,
   D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(capture_.GetAddressOf())));
 }
 void end_capture(){capture_.Reset();}
 bool copy_frame(std::vector<unsigned char>& pixels){
  if(!capture_||!frame_ready())return false;
  auto& f=layout_.Footprint;
  const size_t row=size_t(f.Width)*4;
  pixels.resize(row*f.Height);
  void* data=nullptr;D3D12_RANGE read{0,SIZE_T(capture_bytes_)};
  if(FAILED(capture_->Map(0,&read,&data)))return false;
  for(UINT y=0;y<f.Height;++y)
   std::memcpy(pixels.data()+row*y,static_cast<unsigned char*>(data)+layout_.Offset+size_t(f.RowPitch)*y,row);
  D3D12_RANGE written{0,0};capture_->Unmap(0,&written);
  return true;
 }
 bool start(Dx12Device& d,HWND hwnd,UINT width,UINT height){
  if(chain_||!d.active()||!hwnd||!width||!height)return false;
  Microsoft::WRL::ComPtr<IDXGIFactory2> factory;
  if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))return false;
  DXGI_SWAP_CHAIN_DESC1 desc{};desc.Width=width;desc.Height=height;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=2;desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
  Microsoft::WRL::ComPtr<IDXGISwapChain1> chain;
  if(FAILED(factory->CreateSwapChainForHwnd(d.queue(),hwnd,&desc,nullptr,nullptr,chain.GetAddressOf())))return false;
  if(FAILED(chain.As(&chain_)))return false;
  for(UINT i=0;i<2;++i)if(FAILED(chain_->GetBuffer(i,IID_PPV_ARGS(buffers_[i].GetAddressOf())))){stop();return false;}
  D3D12_DESCRIPTOR_HEAP_DESC heap{};heap.Type=D3D12_DESCRIPTOR_HEAP_TYPE_RTV;heap.NumDescriptors=2;
  if(FAILED(d.device()->CreateDescriptorHeap(&heap,IID_PPV_ARGS(rtv_.GetAddressOf())))||
     FAILED(d.device()->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(allocator_.GetAddressOf())))||
     FAILED(d.device()->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator_.Get(),nullptr,IID_PPV_ARGS(list_.GetAddressOf())))||
     FAILED(list_->Close())||!fence_.start(d)){stop();return false;}
  stride_=d.device()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
  auto handle=rtv_->GetCPUDescriptorHandleForHeapStart();
  for(auto& b:buffers_){d.device()->CreateRenderTargetView(b.Get(),nullptr,handle);handle.ptr+=stride_;}
  D3D12_QUERY_HEAP_DESC q{};q.Type=D3D12_QUERY_HEAP_TYPE_TIMESTAMP;q.Count=2;
  D3D12_HEAP_PROPERTIES hp{};hp.Type=D3D12_HEAP_TYPE_READBACK;hp.CreationNodeMask=1;hp.VisibleNodeMask=1;
  D3D12_RESOURCE_DESC rd{};rd.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;rd.Width=16;rd.Height=1;rd.DepthOrArraySize=1;rd.MipLevels=1;rd.SampleDesc.Count=1;rd.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  if(FAILED(d.queue()->GetTimestampFrequency(&frequency_))||!frequency_||
     FAILED(d.device()->CreateQueryHeap(&q,IID_PPV_ARGS(timestamps_.GetAddressOf())))||
     FAILED(d.device()->CreateCommittedResource(&hp,D3D12_HEAP_FLAG_NONE,&rd,D3D12_RESOURCE_STATE_COPY_DEST,nullptr,IID_PPV_ARGS(readback_.GetAddressOf())))){timestamps_.Reset();readback_.Reset();frequency_=0;}
  gpu_ms_=-1;failed_=false;return true;
 }
 using FrameRecorder=std::function<bool(ID3D12GraphicsCommandList*)>;
 bool clear_frame(Dx12Device& d,bool monitor=true,const FrameRecorder& record={}){
  if(!active()||failed_||!d.active())return false;
  if(FAILED(allocator_->Reset())||FAILED(list_->Reset(allocator_.Get(),nullptr))){failed_=true;return false;}
  if(monitor&&timestamps_)list_->EndQuery(timestamps_.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0);
  const UINT i=chain_->GetCurrentBackBufferIndex();
  D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;b.Transition.pResource=buffers_[i].Get();b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;b.Transition.StateBefore=D3D12_RESOURCE_STATE_PRESENT;b.Transition.StateAfter=D3D12_RESOURCE_STATE_RENDER_TARGET;
  list_->ResourceBarrier(1,&b);
  auto h=rtv_->GetCPUDescriptorHandleForHeapStart();h.ptr+=i*stride_;
  const float color[]={0.04f,0.07f,0.12f,1.0f};list_->ClearRenderTargetView(h,color,0,nullptr);
  if(record){
   const auto desc=buffers_[i]->GetDesc();
   D3D12_VIEWPORT viewport{0,0,float(desc.Width),float(desc.Height),0,1};
   D3D12_RECT scissor{0,0,LONG(desc.Width),LONG(desc.Height)};
   list_->OMSetRenderTargets(1,&h,FALSE,nullptr);
   list_->RSSetViewports(1,&viewport);list_->RSSetScissorRects(1,&scissor);
   if(!record(list_.Get())){
    if(FAILED(list_->Close()))failed_=true;
    return false;
   }
  }
  b.Transition.StateBefore=D3D12_RESOURCE_STATE_RENDER_TARGET;
  if(capture_){
   b.Transition.StateAfter=D3D12_RESOURCE_STATE_COPY_SOURCE;
   list_->ResourceBarrier(1,&b);
   D3D12_TEXTURE_COPY_LOCATION dst{},src{};
   dst.pResource=capture_.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;dst.PlacedFootprint=layout_;
   src.pResource=buffers_[i].Get();src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
   list_->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
   b.Transition.StateBefore=D3D12_RESOURCE_STATE_COPY_SOURCE;
  }
  b.Transition.StateAfter=D3D12_RESOURCE_STATE_PRESENT;list_->ResourceBarrier(1,&b);
  if(monitor&&timestamps_){list_->EndQuery(timestamps_.Get(),D3D12_QUERY_TYPE_TIMESTAMP,1);list_->ResolveQueryData(timestamps_.Get(),D3D12_QUERY_TYPE_TIMESTAMP,0,2,readback_.Get(),0);}
  if(FAILED(list_->Close())){failed_=true;return false;}
  ID3D12CommandList* lists[]={list_.Get()};d.queue()->ExecuteCommandLists(1,lists);
  const HRESULT hr=present();const bool idle=fence_.wait_idle(d);
  gpu_ms_=-1;
  if(monitor&&idle&&readback_&&frequency_){void* raw=nullptr;D3D12_RANGE range{0,16};if(SUCCEEDED(readback_->Map(0,&range,&raw))){const auto* t=static_cast<const UINT64*>(raw);if(t[1]>=t[0])gpu_ms_=1000.0*double(t[1]-t[0])/double(frequency_);D3D12_RANGE written{0,0};readback_->Unmap(0,&written);}}
  failed_=FAILED(hr)||!idle;return !failed_;
 }
 bool resize(Dx12Device& d,UINT width,UINT height){
  if(!active()||!d.active())return false;
  if(!width||!height)return true;
  const auto current=buffers_[0]?buffers_[0]->GetDesc():D3D12_RESOURCE_DESC{};
  if(current.Width==width&&current.Height==height)return true;
  if(capture_)return false;
  if(!fence_.wait_idle(d)){failed_=true;return false;}
  for(auto& buffer:buffers_)buffer.Reset();
  if(FAILED(chain_->ResizeBuffers(2,width,height,DXGI_FORMAT_UNKNOWN,0))){failed_=true;return false;}
  for(UINT i=0;i<2;++i){
   if(FAILED(chain_->GetBuffer(i,IID_PPV_ARGS(buffers_[i].GetAddressOf())))){failed_=true;return false;}
  }
  auto handle=rtv_->GetCPUDescriptorHandleForHeapStart();
  for(auto& buffer:buffers_){
   d.device()->CreateRenderTargetView(buffer.Get(),nullptr,handle);
   handle.ptr+=stride_;
  }
  gpu_ms_=-1;failed_=false;return true;
 }
 // Caller must ensure GPU work has completed before releasing buffers.
 double gpu_ms()const{return gpu_ms_;}
 void stop(){end_capture();timestamps_.Reset();readback_.Reset();frequency_=0;gpu_ms_=-1;fence_.stop();list_.Reset();allocator_.Reset();rtv_.Reset();for(auto& b:buffers_)b.Reset();chain_.Reset();}
 bool active()const{return chain_&&buffers_[0]&&buffers_[1];}
 bool frame_ready()const{return active()&&!failed_;}
 HRESULT present(){return chain_?chain_->Present(capture_?0:1,0):E_FAIL;}
};
}
