#pragma once
#include "dx12_resize_execute.hpp"
#include "intelligence/gpu_experiment.hpp"
#include "../Shaders/verified_resize.hpp"
#include <d3dcompiler.h>

namespace mtb {
namespace gpu_lab=ai::v2::gpu;

// The capability is bound to the exact device object which ran the study.
// No path exists from a serialized result to a live pipeline.
class GpuFilters final {
 using Method=gpu_lab::Method;
 using Shape=gpu_lab::Shape;
 using Bytes=gpu_lab::Bytes;
 Microsoft::WRL::ComPtr<ID3D12Device> owner_;
 Dx12ResizePipeline area_,direct_,tiled_;
 bool area_ok_=false;
 Method enlargement_=Method::Original;

 const Dx12ResizePipeline& pipeline(Method m)const{
  return m==Method::Area?area_:m==Method::Direct?direct_:tiled_;
 }
 static bool compile(ID3D12Device* device,const char* entry,Dx12ResizePipeline& pipeline,
                     std::string& diagnostic,unsigned width){
  const D3D_SHADER_MACRO defines[]={{"GROUP_WIDTH",width==16?"16":"8"},{nullptr,nullptr}};
  Microsoft::WRL::ComPtr<ID3DBlob> blob,errors;
  if(FAILED(D3DCompile(gpu_shader::program,sizeof(gpu_shader::program)-1,nullptr,defines,nullptr,
                       entry,"cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&blob,&errors))){
   diagnostic+=std::string(entry)+" compile failed. ";
   if(errors)diagnostic.append(static_cast<const char*>(errors->GetBufferPointer()),
                                std::min<std::size_t>(errors->GetBufferSize(),256));
   return false;
  }
  if(pipeline.start(device,blob->GetBufferPointer(),blob->GetBufferSize(),width))return true;
  diagnostic+=std::string(entry)+" unavailable. ";
  return false;
 }
 GpuFilters()=default;
public:
 Method select(const Dx12Device& d,Shape s)const{
  if(!d.active()||owner_.Get()!=d.device())return Method::Original;
  if(area_ok_&&s.supports(Method::Area))return Method::Area;
  return s.supports(enlargement_)?enlargement_:Method::Original;
 }
 const Dx12ResizePipeline* verified(const Dx12Device& d,Shape s)const{
  const auto m=select(d,s);
  return m==Method::Original?nullptr:&pipeline(m);
 }
 static gpu_lab::Study describe(const Dx12Device& d){
  gpu_lab::Study result;
  DXGI_ADAPTER_DESC1 desc{};
  LARGE_INTEGER driver{};
  if(!d.describe(desc,driver)){
   result.diagnostic="No usable DX12 adapter or baseline.";return result;
  }
  result.software=(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)!=0;
  char text[1024]{};
  if(!WideCharToMultiByte(CP_UTF8,0,desc.Description,-1,text,sizeof(text),nullptr,nullptr))return result;
  result.adapter=(result.software?"WARP software / ":"DX12 / ")+std::string(text);
  std::ostringstream label;
  label.imbue(std::locale::classic());
  label<<result.adapter<<" / vendor "<<std::hex<<desc.VendorId<<" device "<<desc.DeviceId
       <<" revision "<<desc.Revision<<" driver "<<driver.QuadPart<<" / shader "
       <<ai::v2::learning_detail::hex64(ai::v2::learning_detail::fnv1a64(gpu_shader::program))
       <<" / lab v2";
  result.identity=label.str();
  return result;
 }
 static gpu_lab::Study evaluate(Dx12Device d,const Dx12ResizePipeline& original,
                                gpu_lab::Proposal proposal,const std::atomic<bool>& cancelled){
  using namespace gpu_lab;
  auto result=describe(d);
  if(cancelled||!original.pipeline()||result.identity.empty())return result;
  result.identity+=" / tile "+std::to_string(proposal.width())+"x8";
  auto filters=std::shared_ptr<GpuFilters>(new GpuFilters);
  filters->owner_=d.device();
  auto run=[&](Method m,Shape s,const Bytes& src,Bytes& dst){
   return !cancelled&&execute_dx12_resize(d,m==Method::Original?original:filters->pipeline(m),
       src,s.w,s.h,s.dw,s.dh,dst);
  };
  auto test=[&](Method m,const char* entry,Dx12ResizePipeline& pipeline,Trial& trial){
   trial.method=m;
   if(!cancelled&&compile(d.device(),entry,pipeline,result.diagnostic,
                           m==Method::Tiled?proposal.width():8))
    trial=validate(m,run,cancelled);
   else trial.reason="pipeline unavailable";
  };
  const auto direct=[&]{test(Method::Direct,"directCS",filters->direct_,result.direct);};
  const auto tiled=[&]{test(Method::Tiled,"tiledCS",filters->tiled_,result.tiled);};
  if(proposal.tiled_first){tiled();direct();}else{direct();tiled();}
  test(Method::Area,"areaCS",filters->area_,result.area);
  if(cancelled||!d.active())return result;
  if(result.direct.passed&&result.tiled.passed){
   const Shape shape{129,97,258,194};
   const auto src=fixture(shape,19);
   Bytes reference;
   if(!upscale::alpha_linear_2x(src,shape.w,shape.h,reference))return result;
   std::array<double,7> directTimes{},tileTimes{};
   for(unsigned n=0;n<8&&!cancelled;++n){
    double a=0,b=0;
    const auto timed=[&](Method method,double& us,Trial& trial){
     Bytes pixels;
     if(!execute_dx12_resize(d,filters->pipeline(method),src,shape.w,shape.h,
          shape.dw,shape.dh,pixels,&us)||pixels!=reference){
      trial.passed=false;trial.reason="large panel mismatch";
     }
    };
    if(n%2)timed(Method::Tiled,b,result.tiled);
    timed(Method::Direct,a,result.direct);
    if(!(n%2))timed(Method::Tiled,b,result.tiled);
    if(!result.direct.passed||!result.tiled.passed)break;
    if(n&&a>0&&b>0){
     directTimes[n-1]=a;tileTimes[n-1]=b;
     ++result.timing.pairs;
     result.timing.tile_wins+=b<a;
    }
   }
   if(result.timing.pairs==7){
    std::sort(directTimes.begin(),directTimes.end());
    std::sort(tileTimes.begin(),tileTimes.end());
    result.timing.direct_us=directTimes[3];
    result.timing.tiled_us=tileTimes[3];
   }
  }
  if(cancelled||!d.active())return result;
  filters->area_ok_=result.area.passed;
  filters->enlargement_=result.enlargement=choose(result);
  if(filters->area_ok_||result.enlargement!=Method::Original)result.filters=std::move(filters);
  return result;
 }
};
}
