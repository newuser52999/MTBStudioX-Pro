#pragma once
#include "upscale_runtime.hpp"
#include "dx12_resize_execute.hpp"
#include "image_budget.hpp"
#include "area_resize.hpp"
#include "dx12_verified_filters.hpp"
#include "intelligence/gpu_health.hpp"
namespace mtb::upscale {
inline std::vector<Model> dx12_catalogue(const Dx12Device& d,const Dx12ResizePipeline& p){
 auto models=runtime_catalogue();
 for(auto& m:models)if(m.id=="mtb-lsr-native")m.gpu=d.active()&&p.pipeline()!=nullptr;
 return models;
}
inline bool execute_dx12_provider(
 Dx12Device& d,const Dx12ResizePipeline& p,const settings::UpscaleSelection& selection,
 bool allow_cpu_fallback,const std::vector<std::uint8_t>& src,unsigned w,unsigned h,unsigned dw,unsigned dh,
 std::vector<std::uint8_t>& dst,settings::Compute& actual,RenderPlan plan={},bool* applied=nullptr,
 const std::shared_ptr<const GpuFilters>& filters={},gpu_lab::Method* method=nullptr,gpu_lab::Incident* incident=nullptr){
 if(method)*method=gpu_lab::Method::Original;
 if(incident)*incident={};
 if(applied)*applied=false;
 const auto* candidate=filters&&selection.device==settings::Compute::GPU?filters->verified(d,{w,h,dw,dh}):nullptr;
 const auto proposed=candidate?filters->select(d,{w,h,dw,dh}):gpu_lab::Method::Original;
 auto report=[&](gpu_lab::Fault fault){
  if(!incident)return;
  if(filters)*incident={d.active()?fault:gpu_lab::Fault::DeviceLost,
      proposed,filters->tile_width(),filters->identity()};
  else if(fault==gpu_lab::Fault::Budget||fault==gpu_lab::Fault::Allocation)
   *incident={fault,proposed,0,GpuFilters::describe(d).identity};
 };
 if(filters&&selection.device==settings::Compute::GPU&&!d.active())report(gpu_lab::Fault::DeviceLost);
 ResizeAdapter gpu=[&](const auto& input,unsigned a,unsigned b,unsigned c,unsigned e,auto& output){
  DXGI_QUERY_VIDEO_MEMORY_INFO info{};
  // A deferred study has no filters. Protect the original shader as well.
  const bool unified=filters?filters->radeon():is_radeon_890m(d);
  // Verified candidates perform admission while holding their session
  // lock. The original path always needs a fresh working set.
  auto original_fits=[&]{
   const auto bytes=dx12_uma_bytes(d.device(),UmaWork::Resize,a,b,c,e);
   auto fits=[&]{return gpu_lab::admits_resize(read_uma_memory(d),bytes,c,e,false);};
   if(fits())return true;
   if(!filters)return false;
   filters->release_idle();
   return fits();
  };
  if(unified){
   if(!candidate&&!original_fits()){report(gpu_lab::Fault::Budget);return false;}
  }else if(d.memory(DXGI_MEMORY_SEGMENT_GROUP_LOCAL,info)){
   auto free=info.Budget>info.CurrentUsage?info.Budget-info.CurrentUsage:0;
   const auto need=image_bytes(a,b)+image_bytes(c,e)+64ull*1024*1024;
   if(free<need&&filters){
    filters->release_idle();
    if(d.memory(DXGI_MEMORY_SEGMENT_GROUP_LOCAL,info))
     free=info.Budget>info.CurrentUsage?info.Budget-info.CurrentUsage:0;
   }
   if(free<need){report(gpu_lab::Fault::Budget);return false;}
  }
  if(candidate){
   gpu_lab::Fault stage=gpu_lab::Fault::None;
   if(filters->execute(d,{a,b,c,e},input,output,stage)){
    if(stage==gpu_lab::Fault::Reuse)report(stage);
    if(method)*method=proposed;
    return true;
   }
   // Shared resource setup precedes shader execution. Repeating it on
   // the original pipeline cannot fix a capability or allocator failure.
   if(stage==gpu_lab::Fault::Setup&&d.active())return false;
   report(stage==gpu_lab::Fault::None?gpu_lab::Fault::Dispatch:stage);
   if(!d.active()||stage==gpu_lab::Fault::Budget||stage==gpu_lab::Fault::Reuse||
      (unified&&stage==gpu_lab::Fault::Allocation))return false;
   // Automatic should preserve the alpha-aware result when possible.
   if(allow_cpu_fallback||(unified&&!original_fits()))return false;
  }
  gpu_lab::Fault stage=gpu_lab::Fault::None;
  const bool ok=execute_dx12_resize(d,p,input,a,b,c,e,output,nullptr,&stage);
  if(!ok&&(!d.active()||(!candidate&&stage==gpu_lab::Fault::Allocation)))report(stage);
  return ok;
 };
 const auto dispatch=[&]{
  if(!execute(selection,gpu,{},src,w,h,dw,dh,dst))return false;
  actual=selection.device;
  return true;
 };
 if(candidate&&dispatch())return true;
 // Only Automatic and explicit CPU may use the verified CPU implementation.
 if((allow_cpu_fallback||selection.device==settings::Compute::CPU)&&
    selection.result.status==Status::Ready&&selection.result.backend==Backend::NativeLSR&&
    (plan.try_area(src,w,h,dw,dh,dst)||plan.try_enlarge(src,w,h,dw,dh,dst))){
  actual=settings::Compute::CPU;
  if(applied)*applied=true;
  return true;
 }
 if(!candidate&&dispatch())return true;
 if(!allow_cpu_fallback||selection.result.status!=Status::Ready||
    selection.result.backend!=Backend::NativeLSR||selection.device==settings::Compute::CPU)return false;
 if(!resize_rgba(src,w,h,dw,dh,dst))return false;
 actual=settings::Compute::CPU;
 return true;
}
}
