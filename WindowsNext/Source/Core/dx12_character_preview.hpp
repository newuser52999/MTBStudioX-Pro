#pragma once
#include "dx12_sprite_cache.hpp"
#include "dx12_sprite_frame.hpp"
#include "dx12_hdr_sprite_frame.hpp"
#include "fighting_sprite_assets.hpp"
#include "stage_background.hpp"
namespace mtb::sprites {
class CharacterPreview {
 Dx12SpriteCache cache_;
 Dx12SpritePipeline pipeline_;
 Dx12SpriteBuffer buffer_;
 bool ready_=false;
 // HDR mode (start_hdr): sprites are drawn into a linear RGBA16F scene and
 // encoded to HDR10 PQ in a 10-bit viewport through present_sprites_hdr. The
 // swap chain's colour space is the caller's (hdr::apply_color_space, only
 // when the decision is HDR10). The same textures, cache and batches as SDR.
 mtb::hdr::Dx12HdrSceneFrame scene_frame_;
 mtb::hdr::OutputSettings hdr_settings_{};
 bool hdr_=false;
 // Every Dx12Viewport frame waits for the GPU, so after a frame that
 // succeeded nothing recorded into the scene frame is still in flight and it
 // may follow the back buffer's size before the next one.
 bool follow_back_buffer(Dx12Viewport& viewport,Dx12Device& device){
  if(!hdr_)return true;
  auto* back=viewport.back_buffer();if(!back)return false;
  const auto d=back->GetDesc();
  if(d.Width==scene_frame_.width()&&d.Height==scene_frame_.height())return true;
  return d.Width<=UINT_MAX&&scene_frame_.resize(device.device(),UINT(d.Width),d.Height);
 }
 bool present(Dx12Viewport& viewport,Dx12Device& device,const VertexBatch& batch,bool monitor){
  if(!hdr_)return present_sprites(viewport,device,pipeline_,buffer_,batch,cache_.textures(),cache_.slots(),monitor);
  if(viewport.format()!=mtb::hdr::Dx12HdrEncodePass::kOutputFormat||!follow_back_buffer(viewport,device))return false;
  return present_sprites_hdr(viewport,device,scene_frame_,hdr_settings_,pipeline_,buffer_,batch,cache_.textures(),cache_.slots(),monitor);
 }
 bool present_empty(Dx12Viewport& viewport,Dx12Device& device,bool monitor){
  // SDR: the viewport's clear colour. HDR: the scene's clear colour, encoded.
  if(!hdr_)return viewport.clear_frame(device,monitor);
  return present(viewport,device,VertexBatch{},monitor);
 }
public:
 // format: the back-buffer format of the viewport it will draw into
 // (Dx12Viewport::format()); frames into a viewport of another format are refused.
 bool start(Dx12Device& device,UINT capacity=64,DXGI_FORMAT format=DXGI_FORMAT_R8G8B8A8_UNORM){
  if(ready_||!device.active()||!Dx12Viewport::supported_format(format))return false;
  if(!pipeline_.start(device.device(),format)||!cache_.start(device.device(),capacity))return false;
  ready_=true;return true;
 }
 // HDR10 preview into a 10-bit viewport (R10G10B10A2_UNORM): the sprite
 // pipeline is built for the RGBA16F scene (sRGB texels decoded to linear
 // light) and the scene frame starts at width x height, then follows the
 // back buffer. settings: from hdr::decide_output when its mode is Hdr10.
 bool start_hdr(Dx12Device& device,UINT width,UINT height,const mtb::hdr::OutputSettings& settings,UINT capacity=64){
  if(ready_||!device.active()||!mtb::hdr::valid(settings))return false;
  if(!pipeline_.start(device.device(),mtb::hdr::Dx12HdrSceneFrame::kSceneFormat)){pipeline_={};return false;}
  if(!scene_frame_.start(device.device(),width,height)){pipeline_={};return false;}
  if(!cache_.start(device.device(),capacity)){scene_frame_.stop();pipeline_={};return false;}
  hdr_settings_=settings;hdr_=true;ready_=true;return true;
 }
 bool hdr()const{return hdr_;}
 const mtb::hdr::OutputSettings& hdr_settings()const{return hdr_settings_;}
 // New paper white, HUD level or peak (for example after the window moves to
 // another display). Refused outside HDR mode or for invalid settings.
 bool set_hdr_settings(const mtb::hdr::OutputSettings& settings){
  if(!hdr_||!mtb::hdr::valid(settings))return false;
  hdr_settings_=settings;return true;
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
  if(!hdr_)return present_characters(viewport,device,pipeline_,buffer_,scene,characters,bindings,cache_.textures(),cache_.slots(),width,height,monitor);
  if(!device.active()||!viewport.frame_ready())return false;
  VertexBatch batch;
  if(!prepare_character_batch(scene,characters,bindings,width,height,batch))return false;
  if(batch.vertices.empty())return present_empty(viewport,device,monitor);
  if(!upload_vertices(device.device(),batch,buffer_))return false;
  return present(viewport,device,batch,monitor);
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
 if(batch.vertices.empty())return present_empty(viewport,device,monitor);
 if(!upload_vertices(device.device(),batch,buffer_))return false;
 return present(viewport,device,batch,monitor);
 }
 bool has_texture(std::uint64_t id)const{return cache_.contains(id);}
 bool remove_texture(Dx12Viewport& viewport,Dx12Device& device,std::uint64_t id){
 if(!ready_||!viewport.frame_ready()||!device.active()||!cache_.contains(id))return false;
 if(!viewport.clear_frame(device,false))return false;
 return cache_.remove_after_fence(id);
 }
 // Caller must confirm queue completion or device removal before reset.
 void reset_after_fence(){cache_.reset_after_fence();scene_frame_.stop();pipeline_={};buffer_={};hdr_settings_={};hdr_=false;ready_=false;}
};
}
