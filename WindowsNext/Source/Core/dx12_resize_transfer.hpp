#pragma once
#include <d3d12.h>
#include "dx12_failure.hpp"
#include <new>
#include <wrl/client.h>
#include <vector>
#include <cstdint>
#include <cstring>
namespace mtb {
class Dx12ResizeTransfer {
 Microsoft::WRL::ComPtr<ID3D12Resource> upload_,readback_;
 D3D12_PLACED_SUBRESOURCE_FOOTPRINT src_{},dst_{};
 UINT64 src_bytes_=0,dst_bytes_=0;
 static bool buffer(ID3D12Device* d,UINT64 size,D3D12_HEAP_TYPE type,D3D12_RESOURCE_STATES state,Microsoft::WRL::ComPtr<ID3D12Resource>& out,ai::v2::gpu::Fault* fault){
  D3D12_HEAP_PROPERTIES p{};p.Type=type;p.CreationNodeMask=p.VisibleNodeMask=1;
  D3D12_RESOURCE_DESC r{};r.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;r.Width=size;r.Height=1;r.DepthOrArraySize=1;r.MipLevels=1;r.SampleDesc.Count=1;r.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
  return !dx12_failed(d->CreateCommittedResource(&p,D3D12_HEAP_FLAG_NONE,&r,state,nullptr,IID_PPV_ARGS(&out)),fault);
 }
public:
 bool start(ID3D12Device* d,ID3D12Resource* input,ID3D12Resource* output,const std::vector<std::uint8_t>& rgba,bool readback=true,ai::v2::gpu::Fault* fault=nullptr){
  if(!d||!input||!output)return false;
  auto a=input->GetDesc(),b=output->GetDesc();
  if(a.Format!=DXGI_FORMAT_R8G8B8A8_UNORM||b.Format!=a.Format||a.Width>16384||a.Height>16384||b.Width>16384||b.Height>16384||rgba.size()!=a.Width*a.Height*4)return false;
  d->GetCopyableFootprints(&a,0,1,0,&src_,nullptr,nullptr,&src_bytes_);
  d->GetCopyableFootprints(&b,0,1,0,&dst_,nullptr,nullptr,&dst_bytes_);
  if(!buffer(d,src_bytes_,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,upload_,fault)||(readback&&!buffer(d,dst_bytes_,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST,readback_,fault)))return false;
  return write(rgba,fault);
 }
 // Safe only before submission or after the last fence has completed.
 bool write(const std::vector<std::uint8_t>& rgba,ai::v2::gpu::Fault* fault=nullptr)const{
  const auto& a=src_.Footprint;
  if(!upload_||rgba.size()!=std::size_t(a.Width)*a.Height*4)return false;
  void* raw=nullptr;D3D12_RANGE none{0,0};
  if(dx12_failed(upload_->Map(0,&none,&raw),fault))return false;
  for(UINT y=0;y<a.Height;++y)std::memcpy(static_cast<std::uint8_t*>(raw)+src_.Offset+std::size_t(y)*src_.Footprint.RowPitch,rgba.data()+std::size_t(y)*a.Width*4,a.Width*4);
  upload_->Unmap(0,nullptr);return true;
 }
 bool record_upload(ID3D12GraphicsCommandList* list,ID3D12Resource* input)const{
  if(!list||!input||!upload_)return false;
  D3D12_TEXTURE_COPY_LOCATION a{},b{};a.pResource=upload_.Get();a.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;a.PlacedFootprint=src_;b.pResource=input;b.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
  list->CopyTextureRegion(&b,0,0,0,&a,nullptr);return true;
 }
 bool record_readback(ID3D12GraphicsCommandList* list,ID3D12Resource* output)const{
  if(!list||!output||!readback_)return false;
  D3D12_TEXTURE_COPY_LOCATION a{},b{};a.pResource=output;a.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;b.pResource=readback_.Get();b.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;b.PlacedFootprint=dst_;
  list->CopyTextureRegion(&b,0,0,0,&a,nullptr);return true;
 }
 // Caller must wait for the submitted GPU work before reading or destroying buffers.
 bool read(std::vector<std::uint8_t>& rgba,ai::v2::gpu::Fault* fault=nullptr)const{
  if(!readback_)return false;
  try{
   auto w=dst_.Footprint.Width,h=dst_.Footprint.Height;
   std::vector<std::uint8_t> out(std::size_t(w)*h*4);
   void* raw=nullptr;D3D12_RANGE range{0,static_cast<SIZE_T>(dst_bytes_)};
   if(dx12_failed(readback_->Map(0,&range,&raw),fault))return false;
   for(UINT y=0;y<h;++y)std::memcpy(out.data()+std::size_t(y)*w*4,static_cast<const std::uint8_t*>(raw)+dst_.Offset+std::size_t(y)*dst_.Footprint.RowPitch,std::size_t(w)*4);
   D3D12_RANGE none{0,0};readback_->Unmap(0,&none);rgba.swap(out);return true;
  }catch(const std::bad_alloc&){
   if(fault)*fault=ai::v2::gpu::Fault::Allocation;
   return false;
  }catch(...){return false;}
 }
};
}
