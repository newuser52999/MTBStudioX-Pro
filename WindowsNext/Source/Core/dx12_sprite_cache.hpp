#pragma once
#include "dx12_sprite_image.hpp"
#include "dx12_sprite_draw.hpp"
#include <map>
namespace mtb::sprites {
// One cache per device. Destroy only after queue completion.
class Dx12SpriteCache {
 Dx12SpriteTextures textures_;
 std::map<std::uint64_t,TextureUpload> uploads_;
 std::vector<TextureSlot> slots_;
 UINT capacity_=0;
public:
 bool start(ID3D12Device* device,UINT capacity){
  if(!textures_.start(device,capacity))return false;
  capacity_=capacity;return true;
 }
 bool add(ID3D12Device* device,ID3D12GraphicsCommandList* list,std::uint64_t id,const RgbaImage& image){
  if(!id||!capacity_||uploads_.count(id)||slots_.size()>=capacity_)return false;
  auto& upload=uploads_[id];
  if(!upload_image(device,list,image,upload)){uploads_.erase(id);return false;}
  const auto slot=static_cast<UINT>(slots_.size());
  if(!textures_.bind(device,slot,upload.texture.Get()))return false;
  slots_.push_back({id,slot});return true;
 }
 // Call only after the fence covering all pending uploads has completed.
 void release_staging_after_fence(){for(auto& entry:uploads_)entry.second.staging.Reset();}
 const Dx12SpriteTextures& textures()const{return textures_;}
 const std::vector<TextureSlot>& slots()const{return slots_;}
 bool contains(std::uint64_t id)const{for(const auto& slot:slots_)if(slot.id==id)return true;return false;}
};
}
