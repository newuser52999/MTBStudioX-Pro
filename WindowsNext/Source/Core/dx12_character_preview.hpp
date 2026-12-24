#pragma once
#include "dx12_sprite_cache.hpp"
#include "dx12_sprite_frame.hpp"
#include "dx12_live_sprites.hpp"
#include "dx12_verified_filters.hpp"
#include "intelligence/gpu_health.hpp"
#include "fighting_sprite_assets.hpp"
#include "stage_background.hpp"
namespace mtb::sprites {
class CharacterPreview {
 Dx12SpriteCache cache_;
 Dx12SpritePipeline pipeline_;
 LiveSprites live_;
 std::weak_ptr<const GpuFilters> plan_;
 bool enabled_=false;
 bool present(Dx12Viewport& viewport,Dx12Device& device,VertexBatch& batch,bool monitor,
              const std::shared_ptr<const GpuFilters>& filters,gpu_lab::Incident* incident){
  if(incident)*incident={};
  if(!device.active()||!viewport.frame_ready())return false;
  const bool enabled=filters&&filters->live_preview(device);
  if(enabled!=enabled_||plan_.lock()!=filters){
   plan_=filters;
   enabled_=enabled;
   live_.configure(enabled,enabled&&filters->prefer_stream());
  }
  if(batch.vertices.empty()){
   live_.configure(enabled,enabled&&filters->prefer_stream());
   return viewport.clear_frame(device,monitor);
  }
  live_.conserve(enabled&&filters->conserving());
  const bool failed=live_.failed();
  const auto prepared=live_.prepare_after_fence(device.device(),batch,viewport.presented_revision());
  if(incident&&filters&&!failed&&live_.failed())
   *incident={gpu_lab::Fault::VertexStream,gpu_lab::Method::Original,0,filters->identity()};
  else if(incident&&filters&&live_.pressure())
   *incident={gpu_lab::Fault::Allocation,gpu_lab::Method::Original,0,filters->identity()};
  if(!prepared)return false;
  if(live_.held())return true;
  if(!present_sprites(viewport,device,pipeline_,live_.buffer(),batch,cache_.textures(),cache_.slots(),monitor))return false;
  live_.presented(std::move(batch),viewport.presented_revision());
  return true;
 }
 bool ready_=false;
public:
 const LiveSprites& live()const{return live_;}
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
 bool frame(Dx12Viewport& viewport,Dx12Device& device,const mtb::scene2d::Scene& scene,const std::vector<CharacterAnimation>& characters,const std::vector<TextureBinding>& bindings,double width,double height,bool monitor=true,
             const std::shared_ptr<const GpuFilters>& filters={},gpu_lab::Incident* incident=nullptr){
  if(!ready_)return false;
  for(const auto& binding:bindings)if(!cache_.contains(binding.texture_id))return false;
  VertexBatch batch;
  if(!prepare_character_batch(scene,characters,bindings,width,height,batch))return false;
  return present(viewport,device,batch,monitor,filters,incident);
 }
 bool stage_frame(Dx12Viewport& viewport,Dx12Device& device,const mtb::stage::Background& background,mtb::parallax::Position camera,double zoom,const mtb::scene2d::Scene& scene,const std::vector<CharacterAnimation>& characters,const std::vector<TextureBinding>& bindings,double width,double height,bool monitor=true,
             const std::shared_ptr<const GpuFilters>& filters={},gpu_lab::Incident* incident=nullptr){
 if(!ready_||!device.active()||!viewport.frame_ready()||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0||!unique_character_ids(characters))return false;
 auto commands=background.commands(camera,zoom);
 auto actors=character_render_commands(scene,characters,bindings);
 commands.insert(commands.end(),actors.begin(),actors.end());
 for(const auto& command:commands)if(!cache_.contains(command.texture_id))return false;
 VertexBatch batch;if(!prepare_batch(build_quads(commands,width,height),batch))return false;
 return present(viewport,device,batch,monitor,filters,incident);
 }
 bool remove_texture(Dx12Viewport& viewport,Dx12Device& device,std::uint64_t id){
 if(!ready_||!viewport.frame_ready()||!device.active()||!cache_.contains(id))return false;
 if(!viewport.clear_frame(device,false))return false;
 return cache_.remove_after_fence(id);
 }
 // Caller must confirm queue completion or device removal before reset.
 void reset_after_fence(){cache_.reset_after_fence();pipeline_={};live_=LiveSprites{};plan_.reset();enabled_=ready_=false;}
};
}
