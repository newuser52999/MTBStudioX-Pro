#pragma once
#include "dx12_sprite_cache.hpp"
#include "dx12_sprite_frame.hpp"
#include "fighting_sprite_assets.hpp"
#include "stage_background.hpp"
#ifdef MTB_GROUNDED_PREVIEW
#include "grounded_preview.hpp"
#endif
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
#ifdef MTB_GROUNDED_PREVIEW
  if(!characters.empty() && (GetKeyState(VK_F8)&0x8000) && device.active() && viewport.frame_ready()){
   constexpr auto rig_texture=std::numeric_limits<std::uint64_t>::max();
   if(cache_.contains(rig_texture)||add_texture(viewport,device,rig_texture,RgbaImage{1,1,{55,224,190,255}})){
    VertexBatch batch;
    if(prepare_character_batch(scene,characters,bindings,width,height,batch)&&
       append_grounded_preview(characters.front().binding,width,height,rig_texture,batch)){
     if(!upload_vertices(device.device(),batch,buffer_))return false;
     return present_sprites(viewport,device,pipeline_,buffer_,batch,cache_.textures(),cache_.slots(),monitor);
    }
   }
  }
#endif
  return present_characters(viewport,device,pipeline_,buffer_,scene,characters,bindings,cache_.textures(),cache_.slots(),width,height,monitor);
 }
 bool stage_frame(Dx12Viewport& viewport,Dx12Device& device,const mtb::stage::Background& background,mtb::parallax::Position camera,double zoom,const mtb::scene2d::Scene& scene,const std::vector<CharacterAnimation>& characters,const std::vector<TextureBinding>& bindings,double width,double height,bool monitor=true,const std::vector<RenderSprite>& overlay={}){
 if(!ready_||!device.active()||!viewport.frame_ready()||!std::isfinite(width)||!std::isfinite(height)||width<=0||height<=0||!unique_character_ids(characters))return false;
 // Zoom about the centre of the view so the stage stays in place while zooming.
 auto commands=background.commands(camera,zoom,{width/2,height/2});
 auto actors=character_render_commands(scene,characters,bindings);
 commands.insert(commands.end(),actors.begin(),actors.end());
 commands.insert(commands.end(),overlay.begin(),overlay.end());
 for(const auto& command:commands)if(!cache_.contains(command.texture_id))return false;
 VertexBatch batch;if(!prepare_batch(build_quads(commands,width,height),batch))return false;
 if(batch.vertices.empty())return viewport.clear_frame(device,monitor);
 if(!upload_vertices(device.device(),batch,buffer_))return false;
 return present_sprites(viewport,device,pipeline_,buffer_,batch,cache_.textures(),cache_.slots(),monitor);
 }
 bool has_texture(std::uint64_t id)const{return cache_.contains(id);}
 bool remove_texture(Dx12Viewport& viewport,Dx12Device& device,std::uint64_t id){
 if(!ready_||!viewport.frame_ready()||!device.active()||!cache_.contains(id))return false;
 if(!viewport.clear_frame(device,false))return false;
 return cache_.remove_after_fence(id);
 }
 // Caller must confirm queue completion or device removal before reset.
 void reset_after_fence(){cache_.reset_after_fence();pipeline_={};buffer_={};ready_=false;}
};
}
