#pragma once
#include "dx12_sprite_image.hpp"
#include "dx12_sprite_draw.hpp"
#include <map>
#include <algorithm>
namespace mtb::sprites {
// One cache per device. Destroy only after queue completion.
class Dx12SpriteCache {
 Dx12SpriteTextures textures_;
 std::map<std::uint64_t,TextureUpload> uploads_;
 std::vector<TextureSlot> slots_;
 Microsoft::WRL::ComPtr<ID3D12Device> device_;
 UINT capacity_=0;
 std::uint64_t budget_=default_budget, used_=0;
public:
 static constexpr std::uint64_t default_budget=256ull*1024*1024;
 bool start(ID3D12Device* device,UINT capacity,std::uint64_t budget=default_budget,ai::v2::gpu::Fault* fault=nullptr){
  if(!budget)return false;
  if(!textures_.start(device,capacity,fault))return false;
  slots_.reserve(capacity);
  device_=device;capacity_=capacity;budget_=budget;return true;
 }
 bool add(ID3D12Device* device,ID3D12GraphicsCommandList* list,std::uint64_t id,const RgbaImage& image,ai::v2::gpu::Fault* fault=nullptr){
  if(!id||!capacity_||uploads_.count(id)||slots_.size()>=capacity_)return false;
  if(!device||device!=device_.Get()||!list||!image.width||!image.height||image.width>16384||image.height>16384)return false;
  Microsoft::WRL::ComPtr<ID3D12Device> owner;
  if(FAILED(list->GetDevice(IID_PPV_ARGS(owner.GetAddressOf())))||owner.Get()!=device)return false;
  D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;desc.Width=image.width;desc.Height=image.height;desc.DepthOrArraySize=1;desc.MipLevels=1;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
  const auto allocation=device->GetResourceAllocationInfo(0,1,&desc).SizeInBytes;
  if(!allocation||allocation>budget_-used_)return false;
  UINT slot=0;for(;slot<capacity_;++slot)if(std::none_of(slots_.begin(),slots_.end(),[slot](const auto& entry){return entry.slot==slot;}))break;
  if(slot==capacity_)return false;
  auto& upload=uploads_[id];
  if(!upload_image(device,list,image,upload,fault)||!textures_.bind(device,slot,upload.texture.Get())){
   uploads_.erase(id);
   return false;
  }
  used_+=allocation;
  slots_.push_back({id,slot});return true;
 }
 // Caller must confirm GPU completion before releasing a texture.
 bool remove_after_fence(std::uint64_t id){
 auto slot=std::find_if(slots_.begin(),slots_.end(),[id](const auto& s){return s.id==id;});
 auto upload=uploads_.find(id);if(slot==slots_.end()||upload==uploads_.end()||!device_)return false;
 auto desc=upload->second.texture->GetDesc();auto bytes=device_->GetResourceAllocationInfo(0,1,&desc).SizeInBytes;
 if(bytes>used_||!textures_.release_after_fence(slot->slot))return false;
 used_-=bytes;uploads_.erase(upload);slots_.erase(slot);return true;
 }
 // Call only after the fence covering all pending uploads has completed.
 void release_staging_after_fence(){for(auto& entry:uploads_)entry.second.staging.Reset();}
 std::uint64_t allocated_texture_bytes()const{return used_;}
 std::uint64_t budget_bytes()const{return budget_;}
 // Caller must confirm queue completion before resetting the cache.
 void reset_after_fence(){textures_=Dx12SpriteTextures{};uploads_.clear();slots_.clear();device_.Reset();capacity_=0;used_=0;}
 const Dx12SpriteTextures& textures()const{return textures_;}
 const std::vector<TextureSlot>& slots()const{return slots_;}
 bool contains(std::uint64_t id)const{for(const auto& slot:slots_)if(slot.id==id)return true;return false;}
};
}
