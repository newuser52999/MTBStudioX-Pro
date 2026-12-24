#pragma once
#include "dx12_sprite_cache.hpp"
#include "dx12_sprite_frame.hpp"
#include "image_fit.hpp"
#include "area_resize.hpp"

namespace mtb::sprites {
class ImagePreview {
 Dx12SpriteCache cache_;
 Dx12SpritePipeline pipeline_;
 Dx12SpriteBuffer buffer_;
 VertexBatch batch_;
 bool ready_=false,attempted_=false;
 upscale::RenderPlan active_;
 UINT width_=0,height_=0;
 RgbaImage reduced_;

public:
 // Called for a new source or a changed preview policy after the last
 // submission fence. Filter once per upload, never per presented frame.
 bool prepare(Dx12Device& device,const RgbaImage& image,UINT width,UINT height,upscale::RenderPlan plan){
  if(attempted_||!device.active()||image.pixels.empty()||!width||!height)return false;
  attempted_=true;
  width_=width;
  height_=height;
  active_=plan;
  if(!pipeline_.start(device.device(),DXGI_FORMAT_R8G8B8A8_UNORM)||!cache_.start(device.device(),1))return false;
  mtb::images::FitResult fit;
  if(!mtb::images::fit_image(image.width,image.height,width,height,mtb::images::FitMode::contain,fit))return false;
  const auto& dst=fit.destination;
  const auto w=static_cast<unsigned>(std::round(dst.width));
  const auto h=static_cast<unsigned>(std::round(dst.height));
  if(plan.try_area(image.pixels,image.width,image.height,w,h,reduced_.pixels)||
     plan.try_enlarge(image.pixels,image.width,image.height,w,h,reduced_.pixels)){
   reduced_.width=w;
   reduced_.height=h;
  }
  const auto& texture=reduced_.pixels.empty()?image:reduced_;
  RenderSprite sprite{{1,{dst.x,dst.y,dst.width,dst.height},{0,0,texture.width,texture.height,1,0}},1,0,0,1,1};
  return prepare_batch(build_quads({sprite},width,height),batch_)&&upload_vertices(device.device(),batch_,buffer_);
 }

 // The viewport and offscreen renderer use the same texture and draw path.
 bool record(Dx12Device& device,ID3D12GraphicsCommandList* list,const RgbaImage& source){
  if(!buffer_.resource||!list)return false;
  if(!cache_.contains(1)){
   const auto& texture=reduced_.pixels.empty()?source:reduced_;
   if(!cache_.add(device.device(),list,1,texture))return false;
   reduced_={}; // record_texture_upload has copied the pixels into staging.
  }
  return record_sprites(list,pipeline_,buffer_,batch_,cache_.textures(),cache_.slots());
 }

 bool frame(Dx12Viewport& viewport,Dx12Device& device,const RgbaImage& image,UINT width,UINT height,
            bool monitor,upscale::RenderPlan plan={}){
  if(!width||!height||!viewport.frame_ready())return false;
  // A successful clear_frame waits for its fence. Never release cached
  // resources on a failed submission or timed-out viewport.
  if(ready_&&(plan.coverage!=active_.coverage||plan.alpha_linear!=active_.alpha_linear||width!=width_||height!=height_))reset();
  if(ready_)return present_sprites(viewport,device,pipeline_,buffer_,batch_,cache_.textures(),cache_.slots(),monitor);
  if(!prepare(device,image,width,height,plan))return viewport.clear_frame(device,monitor);
  bool uploaded=false;
  const bool ok=viewport.clear_frame(device,monitor,[&](ID3D12GraphicsCommandList* list){
   uploaded=record(device,list,image);
   return uploaded||!cache_.contains(1);
  });
  if(ok){cache_.release_staging_after_fence();ready_=uploaded;}
  return ok;
 }
 // Only after queue completion or device removal.
 void reset(){
  cache_.reset_after_fence();
  pipeline_={};buffer_={};batch_={};reduced_={};
  ready_=attempted_=false;active_={};
 }
};
}
