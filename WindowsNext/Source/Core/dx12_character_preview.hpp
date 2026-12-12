#pragma once
#include "dx12_sprite_cache.hpp"
#include "dx12_sprite_frame.hpp"
#include "fighting_sprite_assets.hpp"
namespace mtb::sprites {
class CharacterPreview {
 Dx12SpriteCache cache_;
 Dx12SpritePipeline pipeline_;
 Dx12SpriteBuffer buffer_;
 bool ready_=false;
public:
 bool start(Dx12Device& device,UINT capacity=64){
  if(ready_||!device.active())return false;
  if(!pipeline_.start(device.device(),DXGI_FORMAT_R8G8B8A8_UNORM)||!cache_.start(device.device(),capacity))return false;
  ready_=true;return true;
 }
 bool add_texture(Dx12Viewport& viewport,Dx12Device& device,std::uint64_t id,const RgbaImage& image){
  if(!ready_||!viewport.frame_ready()||!device.active()||cache_.contains(id))return false;
  bool added=false;
  const bool ok=viewport.clear_frame(device,false,[&](ID3D12GraphicsCommandList* list){
   added=cache_.add(device.device(),list,id,image);return true;
  });
  if(ok)cache_.release_staging_after_fence();
  return ok&&added;
 }
 bool add_fighter_texture(Dx12Viewport& viewport,Dx12Device& device,const mtb::fighting::FighterSpriteAsset& asset,const RgbaImage& image){
 if(!asset.valid()||image.width!=asset.width||image.height!=asset.height)return false;
 return add_texture(viewport,device,asset.texture,image);
 }
 bool frame(Dx12Viewport& viewport,Dx12Device& device,const mtb::scene2d::Scene& scene,const std::vector<CharacterAnimation>& characters,const std::vector<TextureBinding>& bindings,double width,double height,bool monitor=true){
  if(!ready_)return false;
  for(const auto& binding:bindings)if(!cache_.contains(binding.texture_id))return false;
  return present_characters(viewport,device,pipeline_,buffer_,scene,characters,bindings,cache_.textures(),cache_.slots(),width,height,monitor);
 }
 // Caller must confirm queue completion or device removal before reset.
 void reset_after_fence(){cache_.reset_after_fence();pipeline_={};buffer_={};ready_=false;}
};
}
