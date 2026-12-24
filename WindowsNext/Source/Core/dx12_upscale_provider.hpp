#pragma once
#include "upscale_runtime.hpp"
#include "dx12_resize_execute.hpp"
#include "image_budget.hpp"
#include "area_resize.hpp"
namespace mtb::upscale {
inline std::vector<Model> dx12_catalogue(const Dx12Device& d,const Dx12ResizePipeline& p){
 auto models=runtime_catalogue();
 for(auto& m:models)if(m.id=="mtb-lsr-native")m.gpu=d.active()&&p.pipeline()!=nullptr;
 return models;
}
inline bool execute_dx12_provider(Dx12Device& d,const Dx12ResizePipeline& p,const settings::UpscaleSelection& selection,bool allow_cpu_fallback,const std::vector<std::uint8_t>& src,unsigned w,unsigned h,unsigned dw,unsigned dh,std::vector<std::uint8_t>& dst,settings::Compute& actual,RenderPlan plan={},bool* applied=nullptr){
 if(applied)*applied=false;
 // Only Automatic and explicit CPU may use the verified CPU implementation.
 if((allow_cpu_fallback||selection.device==settings::Compute::CPU)&&
    selection.result.status==Status::Ready&&selection.result.backend==Backend::NativeLSR&&
    (plan.try_area(src,w,h,dw,dh,dst)||plan.try_enlarge(src,w,h,dw,dh,dst))){
  actual=settings::Compute::CPU;
  if(applied)*applied=true;
  return true;
 }
 ResizeAdapter gpu=[&](const auto& input,unsigned a,unsigned b,unsigned c,unsigned e,auto& output){DXGI_QUERY_VIDEO_MEMORY_INFO info{};
 if(d.memory(DXGI_MEMORY_SEGMENT_GROUP_LOCAL,info)){
 const auto free=info.Budget>info.CurrentUsage?info.Budget-info.CurrentUsage:0;
 const auto need=image_bytes(a,b)+image_bytes(c,e)+64ull*1024*1024;
 if(free<need)return false;
 }
 return execute_dx12_resize(d,p,input,a,b,c,e,output);};
 if(execute(selection,gpu,{},src,w,h,dw,dh,dst)){actual=selection.device;return true;}
 if(!allow_cpu_fallback||selection.result.status!=Status::Ready||selection.result.backend!=Backend::NativeLSR||selection.device==settings::Compute::CPU)return false;
 if(!resize_rgba(src,w,h,dw,dh,dst))return false;
 actual=settings::Compute::CPU;return true;
}
}
