#pragma once
#include "dx12_sprite_cache.hpp"
#include "dx12_sprite_frame.hpp"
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
  double scale=(std::min)(double(width)/image.width,double(height)/image.height);
  double w=image.width*scale,h=image.height*scale;
  RenderSprite sprite{{1,{(width-w)/2,(height-h)/2,w,h},{0,0,image.width,image.height,1,0}},1,0,0,1,1};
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
