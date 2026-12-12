#pragma once
#include "dx12_sprite_cache.hpp"
#include "dx12_sprite_frame.hpp"
#include "image_fit.hpp"
namespace mtb::sprites {
class ImagePreview {
 Dx12SpriteCache cache_;
 Dx12SpritePipeline pipeline_;
 Dx12SpriteBuffer buffer_;
 VertexBatch batch_;
 bool ready_=false,attempted_=false;
public:
 bool frame(Dx12Viewport& viewport,Dx12Device& device,const RgbaImage& image,UINT width,UINT height,bool monitor){
  if(!width||!height)return false;
  if(ready_)return present_sprites(viewport,device,pipeline_,buffer_,batch_,cache_.textures(),cache_.slots(),monitor);
  if(attempted_||image.pixels.empty())return viewport.clear_frame(device,monitor);
  attempted_=true;
  if(!pipeline_.start(device.device(),DXGI_FORMAT_R8G8B8A8_UNORM)||!cache_.start(device.device(),1))return viewport.clear_frame(device,monitor);
  mtb::images::FitResult fit;
  if(!mtb::images::fit_image(image.width,image.height,width,height,mtb::images::FitMode::contain,fit))return viewport.clear_frame(device,monitor);
  const auto sx=static_cast<unsigned>(fit.source.u*image.width),sy=static_cast<unsigned>(fit.source.v*image.height);
  const auto sw=static_cast<unsigned>(fit.source.width*image.width),sh=static_cast<unsigned>(fit.source.height*image.height);
  RenderSprite sprite{{1,{fit.destination.x,fit.destination.y,fit.destination.width,fit.destination.height},{sx,sy,sw,sh,1,0}},1,0,0,1,1};
  if(!prepare_batch(build_quads({sprite},width,height),batch_)||!upload_vertices(device.device(),batch_,buffer_))return viewport.clear_frame(device,monitor);
  bool uploaded=false;
  bool ok=viewport.clear_frame(device,monitor,[&](ID3D12GraphicsCommandList* list){
   uploaded=cache_.add(device.device(),list,1,image);
   return !uploaded||record_sprites(list,pipeline_,buffer_,batch_,cache_.textures(),cache_.slots());
  });
  if(ok){cache_.release_staging_after_fence();ready_=uploaded;}
  return ok;
 }
 // Only after queue completion or device removal.
 void reset(){cache_.reset_after_fence();pipeline_={};buffer_={};batch_={};ready_=attempted_=false;}
};
}
