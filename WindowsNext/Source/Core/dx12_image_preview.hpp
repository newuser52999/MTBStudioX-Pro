#pragma once
#include "dx12_sprite_cache.hpp"
#include "dx12_sprite_frame.hpp"
#include "image_fit.hpp"
#include "area_resize.hpp"
#include "dx12_verified_filters.hpp"
#include "intelligence/gpu_health.hpp"
#include "intelligence/gpu_live.hpp"

namespace mtb::sprites {
// Check the current image and viewport, since a new filter plan or a
// window resize can change the cheapest upload while memory is scarce.
inline bool preview_upload_fits(ID3D12Device* device,const gpu_lab::UmaMemory& memory,
                                UINT w,UINT h,UINT width,UINT height,upscale::RenderPlan plan){
 const auto original=dx12_uma_bytes(device,UmaWork::Preview,w,h);
 if(original&&memory.permits(original))return true;
 // Compute needs the full source plus its output. Only a supported CPU
 // reduction can fit a smaller working set than the original upload.
 mtb::images::FitResult fit;
 if(!plan.coverage||!mtb::images::fit_image(w,h,width,height,mtb::images::FitMode::contain,fit))return false;
 const auto dw=static_cast<UINT>(std::round(fit.destination.width));
 const auto dh=static_cast<UINT>(std::round(fit.destination.height));
 if(!upscale::area_supported(w,h,dw,dh))return false;
 const auto upload=dx12_uma_bytes(device,UmaWork::Preview,dw,dh);
 return upload&&memory.permits(upload,4ull*dw*dh);
}

class ImagePreview {
 Dx12SpriteCache cache_;
 Dx12SpritePipeline pipeline_;
 Dx12SpriteBuffer buffer_;
 VertexBatch batch_;
 bool ready_=false,attempted_=false,record_failed_=false;
 upscale::RenderPlan active_;
 UINT width_=0,height_=0;
 RgbaImage reduced_;
 std::shared_ptr<const GpuFilters> filters_;
 const Dx12ResizePipeline* shader_=nullptr;
 Dx12ResizeResources resources_;
 Dx12ResizeTransfer transfer_;
 Dx12SpriteTextures filtered_;
 gpu_lab::Shape shape_{};
 gpu_lab::FrameHold hold_;
 bool held_=false,limited_=false,unified_=false;
 gpu_lab::Fault upload_fault_=gpu_lab::Fault::None;
 gpu_lab::UmaStudyRecovery recovery_;

 bool dispatch(ID3D12GraphicsCommandList* list){
  auto transition=[&](ID3D12Resource* r,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after){
   D3D12_RESOURCE_BARRIER b{};
   b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
   b.Transition={r,D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES,before,after};
   list->ResourceBarrier(1,&b);
  };
  if(!transfer_.record_upload(list,resources_.input()))return false;
  transition(resources_.input(),D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
  if(!shader_->record(list,resources_.heap(),resources_.srv(),resources_.uav(),
                      shape_.w,shape_.h,shape_.dw,shape_.dh))return false;
  transition(resources_.output(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
  return record_sprites(list,pipeline_,buffer_,batch_,filtered_,{{1,0}});
 }

public:
 bool held()const{return held_;}
 bool waiting()const{return recovery_.waiting();}
 bool limited()const{return limited_;}
 bool uses_compute()const{return shader_!=nullptr;}
 // Called for a new source or a changed preview policy after the last
 // submission fence. Filter once per upload, never per presented frame.
 bool prepare(Dx12Device& device,const RgbaImage& image,UINT width,UINT height,upscale::RenderPlan plan,std::shared_ptr<const GpuFilters> filters={},
              const gpu_lab::UmaMemory* additional_limit=nullptr){
  if(attempted_||!device.active()||image.pixels.empty()||!width||!height)return false;
  attempted_=true;
  width_=width;
  height_=height;
  active_=plan;
  mtb::images::FitResult fit;
  if(!mtb::images::fit_image(image.width,image.height,width,height,mtb::images::FitMode::contain,fit))return false;
  const auto& dst=fit.destination;
  const auto w=static_cast<unsigned>(std::round(dst.width));
  const auto h=static_cast<unsigned>(std::round(dst.height));
  filters_=std::move(filters);
  shape_={image.width,image.height,w,h};
  // Read only on a new upload. A diagnostic cap can tighten admission,
  // never bypass an actual Radeon budget or authorize a new shader.
  unified_=filters_?filters_->radeon():is_radeon_890m(device);
  const bool unified=unified_;
  auto memory=unified?read_uma_memory(device):gpu_lab::UmaMemory{};
  auto estimate=[&](UINT a,UINT b,UINT c=0,UINT e=0){
   return unified||additional_limit?dx12_uma_bytes(device.device(),UmaWork::Preview,a,b,c,e):0;
  };
  auto fits=[&](std::uint64_t gpu,std::uint64_t cpu=0){
   if(!unified&&!additional_limit)return true;
   return gpu&&(!unified||memory.permits(gpu,cpu))&&
          (!additional_limit||additional_limit->permits(gpu,cpu));
  };
  // Keep the compute result in GPU memory. The sprite pass samples it in
  // this same submission, without a CPU readback or a second upload.
  if(filters_&&image.pixels.size()<=64u*1024*1024&&std::uint64_t(w)*h<=16u*1024*1024){
   const auto* shader=filters_->verified(device,shape_);
   auto* d=device.device();
   const auto need=estimate(image.width,image.height,w,h);
   if(shader&&unified&&!fits(need)){
    filters_->release_idle();
    memory=read_uma_memory(device);
   }
   if(shader&&!fits(need))limited_=true;
   if(shader&&!limited_&&resources_.start(d,image.width,image.height,w,h,&upload_fault_)&&
      transfer_.start(d,resources_.input(),resources_.output(),image.pixels,false,&upload_fault_)&&
      filtered_.start(d,1,&upload_fault_)&&filtered_.bind(d,0,resources_.output()))shader_=shader;
   else{
    resources_={};transfer_={};filtered_={};
    if(upload_fault_==gpu_lab::Fault::Allocation){
     limited_=true;
     if(!device.active())return false;
     if(unified){
      filters_->release_idle();
      memory=read_uma_memory(device);
     }
    }
   }
  }
  const bool refused=unified&&upload_fault_==gpu_lab::Fault::Allocation;
  if(!shader_&&(!refused||4ull*w*h<image.pixels.size())&&
     (plan.coverage||plan.alpha_linear)&&fits(estimate(w,h),4ull*w*h)&&
     (plan.try_area(image.pixels,image.width,image.height,w,h,reduced_.pixels)||
     plan.try_enlarge(image.pixels,image.width,image.height,w,h,reduced_.pixels))){
   reduced_.width=w;
   reduced_.height=h;
  }
  const auto& texture=reduced_.pixels.empty()?image:reduced_;
  // If the driver already rejected a working set, avoid immediately
  // retrying the full input upload on UMA. A reduced CPU result can fit.
  if(!shader_&&reduced_.pixels.empty()&&
     (refused||!fits(estimate(texture.width,texture.height)))){
   limited_=true;
   return false;
  }
  if(!pipeline_.start(device.device(),DXGI_FORMAT_R8G8B8A8_UNORM,&upload_fault_))return false;
  if(!shader_&&!cache_.start(device.device(),1,Dx12SpriteCache::default_budget,&upload_fault_))return false;
  RenderSprite sprite{{1,{dst.x,dst.y,dst.width,dst.height},{0,0,shader_?w:texture.width,shader_?h:texture.height,1,0}},1,0,0,1,1};
  return prepare_batch(build_quads({sprite},width,height),batch_)&&upload_vertices(device.device(),batch_,buffer_,&upload_fault_);
 }

 // The viewport and offscreen renderer use the same texture and draw path.
 bool record(Dx12Device& device,ID3D12GraphicsCommandList* list,const RgbaImage& source){
  if(!buffer_.resource||!list)return false;
  if(shader_){
   const bool submitted=dispatch(list);
   if(!submitted)record_failed_=true;
   return submitted;
  }
  if(!cache_.contains(1)){
   const auto& texture=reduced_.pixels.empty()?source:reduced_;
   if(!cache_.add(device.device(),list,1,texture,&upload_fault_))return false;
   reduced_={}; // record_texture_upload has copied the pixels into staging.
  }
  return record_sprites(list,pipeline_,buffer_,batch_,cache_.textures(),cache_.slots());
 }

 bool frame(Dx12Viewport& viewport,Dx12Device& device,const RgbaImage& image,UINT width,UINT height,
            bool monitor,upscale::RenderPlan plan={},std::shared_ptr<const GpuFilters> filters={},
            gpu_lab::Incident* incident=nullptr){
  held_=false;
  if(incident)*incident={};
  if(!width||!height||!viewport.frame_ready()||!device.active())return false;
  // An empty editor needs the background on initial display, damage and
  // the same bounded refresh as a still image. Never retain old content
  // on a transition to empty, even when an upload was waiting for RAM.
  if(image.pixels.empty()){
   if(attempted_||recovery_.waiting())reset();
   if(hold_.current(viewport.presented_revision())){
    held_=true;
    return true;
   }
   if(!viewport.clear_frame(device,monitor))return false;
   hold_.mark(viewport.presented_revision());
   return true;
  }
  const auto now=gpu_lab::UmaGuard::Clock::now();
  const bool retry=recovery_.waiting();
  if(retry&&!recovery_.ready(now,[&]{return read_uma_memory(device);},[&](const auto& memory){
   return preview_upload_fits(device.device(),memory,image.width,image.height,width,height,plan);
  })){
   held_=true;
   return true;
  }
  // A successful clear_frame waits for its fence. Never release cached
  // resources on a failed submission or timed-out viewport.
  if(ready_&&(filters!=filters_||plan.coverage!=active_.coverage||plan.alpha_linear!=active_.alpha_linear||width!=width_||height!=height_))reset();
  if(ready_){
   if(filters_&&filters_->live_preview(device)&&hold_.current(viewport.presented_revision())){
    held_=true;
    return true;
   }
   const bool ok=shader_?present_sprites(viewport,device,pipeline_,buffer_,batch_,filtered_,{{1,0}},monitor):
       present_sprites(viewport,device,pipeline_,buffer_,batch_,cache_.textures(),cache_.slots(),monitor);
   if(ok)hold_.mark(viewport.presented_revision());
   return ok;
  }
  auto report_allocation=[&]{
   if(incident&&upload_fault_==gpu_lab::Fault::Allocation&&device.active()){
    *incident={upload_fault_,gpu_lab::Method::Original,0,
               filters_?filters_->identity():GpuFilters::describe(device).identity,true};
   }
  };
  auto rejected=[&]{
   // Only enter after failed preparation or an unsubmitted recording.
   // A lost device or an uncertain fence must retain its resources.
   if(!viewport.frame_ready()||!device.active())return false;
   report_allocation();
   const bool allocation=upload_fault_==gpu_lab::Fault::Allocation;
   const bool wait=!retry&&(allocation?unified_:limited_);
   reset();
   if(!wait){viewport.clear_frame(device,monitor);return false;}
   const auto cooldown=filters?filters->preview_backoff(now):gpu_lab::PressureHistory::delay(1);
   recovery_.arm(now,allocation?cooldown:0);
   return viewport.clear_frame(device,monitor);
  };
  if(!prepare(device,image,width,height,plan,filters))return rejected();
  const bool ok=viewport.clear_frame(device,monitor,[&](ID3D12GraphicsCommandList* list){
   const bool uploaded=record(device,list,image);
   // A rejected recording may reference a partially bound texture.
   // Never submit it or present the empty clear in its place.
   return uploaded;
  });
  if(!ok&&!record_failed_)return rejected();
  if(ok)report_allocation(); // Count even a completely recovered upload once.
  if(incident&&record_failed_&&filters_){
   *incident={gpu_lab::Fault::Preview,filters_->select(device,shape_),filters_->tile_width(),filters_->identity()};
  }
  if(ok){
   cache_.release_staging_after_fence();
   transfer_={};resources_={}; // filtered_ owns the output until reset

   ready_=true;
   hold_.mark(viewport.presented_revision());
  }
  return ok;
 }
 // Only after queue completion or device removal.
 void reset(){
  cache_.reset_after_fence();
  filters_.reset();shader_=nullptr;resources_={};transfer_={};filtered_={};
  pipeline_={};buffer_={};batch_={};reduced_={};
  hold_={};held_=limited_=unified_=false;recovery_.cancel();
  upload_fault_=gpu_lab::Fault::None;
  ready_=attempted_=record_failed_=false;active_={};
 }
};
}
