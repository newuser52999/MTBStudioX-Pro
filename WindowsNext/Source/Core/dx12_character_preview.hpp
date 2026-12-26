#pragma once
#include "dx12_sprite_cache.hpp"
#include "preview_target_budget.hpp"
#include <memory>
#include "dx12_sprite_frame.hpp"
#include "dx12_hdr_sprite_frame.hpp"
#include "dx12_preview_temporal.hpp"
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
 float scale_=1.f;
 ULONGLONG retry_after_=0;
 using Resource=Microsoft::WRL::ComPtr<ID3D12Resource>;
 using Budget=graphics::PreviewTargetBudget<Resource>;
 std::unique_ptr<Budget> budget_;
 graphics::TemporalPreview temporal_;
 bool request_rays_=false;
 bool reserve_target(Dx12Device& device,UINT w,UINT h){
  if(!budget_)return true;
  DXGI_QUERY_VIDEO_MEMORY_INFO info{};
  if(!device.memory(DXGI_MEMORY_SEGMENT_GROUP_LOCAL,info)||info.CurrentUsage>=info.Budget)return false;
  auto snapshot=memory::query_host_uma_snapshot(memory::kDefaultHx470PhysicalBytes,memory::kDefaultOsReservedBytes,true);
  snapshot.live_gpu_budget_bytes=info.Budget-info.CurrentUsage;
  const auto desc=mtb::hdr::Dx12HdrSceneFrame::target_desc(w,h);
  const auto bytes=device.device()->GetResourceAllocationInfo(0,1,&desc).SizeInBytes;
  return bytes!=UINT64_MAX&&budget_->reserve(snapshot,bytes);
 }
 // Every Dx12Viewport frame waits for the GPU, so after a frame that
 // succeeded nothing recorded into the scene frame is still in flight and it
 // may follow the back buffer's size before the next one.
 bool follow_back_buffer(Dx12Viewport& viewport,Dx12Device& device){
  if(!hdr_)return true;
  auto* back=viewport.back_buffer();if(!back)return false;
  const auto d=back->GetDesc();
  if(d.Width>16384)return false;
  const UINT w=graphics::preview_side(UINT(d.Width),scale_),h=graphics::preview_side(d.Height,scale_);
  if(!w||!h)return false;
  if(w==scene_frame_.width()&&h==scene_frame_.height())return true;
  const auto signal=viewport.last_signal(),completed=viewport.completed_signal();
  if(completed!=signal)return false;
  const bool fits=scene_frame_.width()<=d.Width&&scene_frame_.height()<=d.Height;
  if(!signal&&fits)return true; // First frame on a new chain, no retirement fence yet.
  const auto now=GetTickCount64();
  if(fits&&now<retry_after_)return true;
  if(!temporal_.release(viewport,budget_.get()))return false;
  if(!reserve_target(device,w,h)){retry_after_=now+1000;return fits;}
  Resource old=scene_frame_.scene();
  if(!scene_frame_.try_resize_after_fence(device.device(),w,h)){
   retry_after_=now+1000;
   if(budget_)budget_->cancel();
   return fits;
  }
  retry_after_=0;
  return !budget_||budget_->commit(old,signal,completed);
 }
 bool present(Dx12Viewport& viewport,Dx12Device& device,const VertexBatch& batch,bool monitor){
  if(!hdr_)return present_sprites(viewport,device,pipeline_,buffer_,batch,cache_.textures(),cache_.slots(),monitor);
  if(viewport.format()!=mtb::hdr::Dx12HdrEncodePass::kOutputFormat||!follow_back_buffer(viewport,device))return false;
  if(temporal_.present(viewport,device,scene_frame_,hdr_settings_,batch,buffer_,cache_.textures(),
     cache_.slots(),budget_.get(),monitor,request_rays_))return true;
  if(!viewport.frame_ready())return false;
  return present_sprites_hdr(viewport,device,scene_frame_,hdr_settings_,pipeline_,buffer_,batch,cache_.textures(),cache_.slots(),monitor,true);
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
 // Switch only after viewport completion. Preserve uploaded stage and fighter assets.
 bool change_output_after_fence(Dx12Device& device,UINT width,UINT height,const mtb::hdr::OutputSettings* settings){
  if(!ready_||!device.active())return false;
  if(!settings&&!hdr_)return true;
  Dx12SpritePipeline next;
  if(!settings){
   if(!next.start(device.device(),DXGI_FORMAT_R8G8B8A8_UNORM))return false;
   temporal_={};scene_frame_.stop();budget_.reset();hdr_=false;hdr_settings_={};
  }else{
   if(hdr_||!mtb::hdr::valid(*settings))return false;
   const auto w=graphics::preview_side(width,scale_),h=graphics::preview_side(height,scale_);
   if(!w||!h||!next.start(device.device(),mtb::hdr::Dx12HdrSceneFrame::kSceneFormat))return false;
   D3D12_FEATURE_DATA_ARCHITECTURE arch{};
   if(FAILED(device.device()->CheckFeatureSupport(D3D12_FEATURE_ARCHITECTURE,&arch,sizeof(arch))))return false;
   if(arch.UMA)budget_=std::make_unique<Budget>();
   Resource empty;
   if(!reserve_target(device,w,h)||!scene_frame_.start(device.device(),w,h)||
      (budget_&&!budget_->commit(empty,0,0))){
    temporal_={};scene_frame_.stop();budget_.reset();return false;
   }
   hdr_settings_=*settings;hdr_=true;
  }
  retry_after_=0;
  pipeline_=std::move(next);
  return true;
 }
 bool set_render_scale(float scale){
  if(!graphics::preview_side(1,scale))return false;
  scale_=scale;return true;
 }
 UINT render_width()const{return scene_frame_.width();}
 UINT render_height()const{return scene_frame_.height();}
 void request_ray_shadows(bool enabled){request_rays_=enabled;}
 ID3D12Resource* resolved_after_fence()const{return temporal_.resolved_after_fence();}
 bool temporal_active()const{return temporal_.active();}
 bool ray_shadows_active()const{return temporal_.ray_active();}
 std::uint64_t preview_uma_bytes()const{return budget_?budget_->live_bytes():0;}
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
  },!hdr_); // Upload and fence without presenting an unencoded clear on a PQ chain.
  if(ok)cache_.release_staging_after_fence();
  // Removal changes the draw ranges. Invalidate on upload too, since an
  // ID may be removed and reused between two otherwise identical frames.
  if(added)temporal_.invalidate();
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
 if(!hdr_&&!viewport.clear_frame(device,false))return false;
 if(hdr_&&viewport.completed_signal()!=viewport.last_signal())return false;
 return cache_.remove_after_fence(id);
 }
 // Caller must confirm queue completion or device removal before reset.
 void reset_after_fence(){cache_.reset_after_fence();temporal_={};scene_frame_.stop();budget_.reset();scale_=1.f;retry_after_=0;pipeline_={};buffer_={};hdr_settings_={};hdr_=false;ready_=false;}
};
}
