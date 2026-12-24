#pragma once
#include "dx12_resize_reuse.hpp"
#include "dx12_vertex_study.hpp"
#include "dx12_uma.hpp"
#include <mutex>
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
 Dx12ResizePipeline area_,direct_,tiled_,half_,quad_;
 bool area_ok_=false,live_ok_=false,stream_first_=false,reserve_=false;
 std::array<Method,2> enlarge_{},halve_{};
 std::string identity_;
 unsigned tile_width_=0;
 std::array<bool,4> reuse_{};
 mutable std::mutex session_mutex_;
 mutable Dx12ResizeSession session_;
 mutable bool disable_reuse_=false;
 bool radeon_=false;
 // Only the editor thread updates or reads the guard. Jobs see one atomic flag.
 mutable gpu_lab::UmaGuard guard_;
 mutable std::atomic<bool> conserve_{false};

 const Dx12ResizePipeline& pipeline(Method m)const{
  switch(m){
  case Method::Half:return half_;
  case Method::Quad:return quad_;
  case Method::Area:return area_;
  case Method::Direct:return direct_;
  default:return tiled_;
  }
 }
 static bool compile(ID3D12Device* device,const char* entry,Dx12ResizePipeline& pipeline,
                     std::string& diagnostic,unsigned width,bool quad,gpu_lab::Fault& stage){
  const D3D_SHADER_MACRO defines[]={{"GROUP_WIDTH",width==16?"16":"8"},{nullptr,nullptr}};
  Microsoft::WRL::ComPtr<ID3DBlob> blob,errors;
  if(dx12_failed(D3DCompile(gpu_shader::program,sizeof(gpu_shader::program)-1,nullptr,defines,nullptr,
                       entry,"cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,&blob,&errors),&stage)){
   diagnostic+=std::string(entry)+" compile failed. ";
   if(errors)diagnostic.append(static_cast<const char*>(errors->GetBufferPointer()),
                                std::min<std::size_t>(errors->GetBufferSize(),256));
   return false;
  }
  if(pipeline.start(device,blob->GetBufferPointer(),blob->GetBufferSize(),width,quad,&stage))return true;
  diagnostic+=std::string(entry)+" unavailable. ";
  return false;
 }
 GpuFilters()=default;
public:
 const std::string& identity()const{return identity_;}
 bool live_preview(const Dx12Device& d)const{
  return live_ok_&&d.active()&&owner_.Get()==d.device();
 }
 bool prefer_stream()const{return stream_first_;}
 bool reserve_vertices()const{return reserve_;}
 bool radeon()const{return radeon_;}
 bool conserving()const{return conserve_.load(std::memory_order_relaxed);}
 // The UI reports this same incident immediately after frame() returns.
 unsigned preview_backoff(gpu_lab::UmaGuard::Clock::time_point now)const{
  return gpu_lab::PressureHistory::delay(guard_.next_strikes(now));
 }
 const gpu_lab::UmaMemory& last_memory()const{return guard_.last();}
 void update_memory(const Dx12Device& device,bool pressure=false)const{
  if(!radeon_||owner_.Get()!=device.device())return;
  const auto now=gpu_lab::UmaGuard::Clock::now();
  if(pressure)guard_.pressure(now);
  if(!guard_.tick(now,[&]{return read_uma_memory(device);})&&!pressure)return;
  conserve_.store(guard_.conserving(),std::memory_order_relaxed);
  if(guard_.conserving()){
   std::unique_lock<std::mutex> lock(session_mutex_,std::try_to_lock);
   if(lock.owns_lock())session_=Dx12ResizeSession{};
  }
 }
 unsigned tile_width()const{return tile_width_;}
 Method select(const Dx12Device& d,Shape s)const{
  if(!d.active()||owner_.Get()!=d.device())return Method::Original;
  const auto index=gpu_lab::bucket(s);
  if(s.supports(Method::Half)&&halve_[index]!=Method::Original)return halve_[index];
  if(area_ok_&&s.supports(Method::Area))return Method::Area;
  return s.supports(enlarge_[index])?enlarge_[index]:Method::Original;
 }
 const Dx12ResizePipeline* verified(const Dx12Device& d,Shape s)const{
  const auto m=select(d,s);
  return m==Method::Original?nullptr:&pipeline(m);
 }
 // The capability owns at most one completed working set. Never share
 // command allocators or staging buffers with the preview or another job.
 void release_idle()const{
  std::lock_guard<std::mutex> lock(session_mutex_);
  session_=Dx12ResizeSession{};
 }
 bool execute(Dx12Device& device,gpu_lab::Shape s,const Bytes& src,Bytes& output,
              gpu_lab::Fault& fault,bool* reused=nullptr,
              const gpu_lab::UmaMemory* additional_limit=nullptr)const{
  using gpu_lab::Fault;
  if(reused)*reused=false;
  fault=Fault::None;
  const auto* chosen=verified(device,s);
  if(!chosen)return false;
  const unsigned index=gpu_lab::bucket(s)+(s.dw<s.w?2:0);
  bool retry=false;
  {
   std::lock_guard<std::mutex> lock(session_mutex_);
   const bool eligible=s.supports(Method::Direct)||s.supports(Method::Half);
   bool retain=!conserving()&&!disable_reuse_&&eligible&&reuse_[index]&&
               Dx12ResizeSession::cacheable(s.w,s.h,s.dw,s.dh);
   bool warm=retain&&session_.matches(device,s.w,s.h,s.dw,s.dh);
   // Test admission under the same lock as use. A fresh operation always
   // includes the driver-reported footprint. A diagnostic can only tighten it.
   auto fits=[&](bool resident){
    if(!radeon_&&!additional_limit)return true;
    const auto bytes=resident?0:dx12_uma_bytes(device.device(),UmaWork::Resize,s.w,s.h,s.dw,s.dh);
    if(bytes>64*gpu_lab::mib)retain=false;
    auto admits=[&](const gpu_lab::UmaMemory& ram){
     return gpu_lab::admits_resize(ram,bytes,s.dw,s.dh,resident);
    };
    return (!radeon_||admits(read_uma_memory(device)))&&(!additional_limit||admits(*additional_limit));
   };
   if(!warm||!fits(true)){
    // Re-read after releasing a mismatched or unaffordable working set.
    session_=Dx12ResizeSession{};
    warm=false;
    if(!fits(false)){fault=Fault::Budget;return false;}
   }
   if(retain){
    if(session_.run(device,*chosen,src,s.w,s.h,s.dw,s.dh,output,nullptr,&fault,reused,warm))return true;
    session_=Dx12ResizeSession{};
    if(!warm||fault==Fault::Budget||fault==Fault::Allocation||!device.active())return false;
    disable_reuse_=true;
    // A failed warm update cannot transfer its reduced allowance to a retry.
    if(!fits(false)){fault=Fault::Reuse;return false;}
    retry=true;
   }
  }
  const bool ok=execute_dx12_resize(device,*chosen,src,s.w,s.h,s.dw,s.dh,output,nullptr,&fault);
  if(ok&&retry)fault=Fault::Reuse;
  return ok;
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
       <<" / lab v4";
  result.identity=label.str();
  return result;
 }
 static gpu_lab::Study evaluate(Dx12Device d,const Dx12ResizePipeline& original,
                                gpu_lab::Proposal proposal,const std::atomic<bool>& cancelled){
  using namespace gpu_lab;
  auto result=describe(d);
  if(cancelled||!original.pipeline()||result.identity.empty()){result.device_lost=!d.active();return result;}
  const auto identity=result.identity;
  result.identity+=" / tile "+std::to_string(proposal.width())+"x8";
  try{
  auto filters=std::shared_ptr<GpuFilters>(new GpuFilters);
  filters->owner_=d.device();
  filters->radeon_=is_radeon_890m(d);
  // Admission for optional studies is stricter than for a user resize.
  // Recheck at phase boundaries outside all measured intervals.
  if(filters->radeon_){
   filters->guard_.restore(proposal.pressure,PressureHistory::utc(),UmaGuard::Clock::now());
   filters->update_memory(d);
   if(!result.admit_uma(filters->last_memory(),d.active()))return result;
   result.diagnostic+=filters->conserving()?"Radeon 890M UMA conserving memory. ":"Radeon 890M UMA adaptive mode. ";
  }
  // The editor may be presenting during this entire study. Keep validation
  // uploads, readbacks and timestamp trials off the swap chain's queue.
  // Only immutable pipelines survive the study, bound to this same device.
  Dx12Device worker;
  Fault setup=Fault::Setup;
  if(dx12_failed(d.create_study_context(worker),&setup)){
   result.interrupt(setup,d.active());
   return result;
  }
  d=std::move(worker);
  result.diagnostic+="Independent study queue. ";
  filters->identity_=identity;
  filters->tile_width_=proposal.width();
  Fault stage=Fault::None;
  bool baseline_failed=false;
  auto run=[&](Method m,Shape s,const Bytes& src,Bytes& dst){
   const bool ok=!cancelled&&execute_dx12_resize(d,m==Method::Original?original:filters->pipeline(m),
       src,s.w,s.h,s.dw,s.dh,dst,nullptr,&stage);
   if(!ok&&m==Method::Original)baseline_failed=true;
   return ok;
  };
  auto test=[&](Method m,const char* entry,Dx12ResizePipeline& pipeline,Trial& trial){
   if(cancelled||result.memory_deferred||result.setup_failed||result.device_lost||!d.active())return;
   if(proposal.blocked&bit(m)){result.skipped|=bit(m);return;}
   trial.method=m;
   stage=Fault::None;baseline_failed=false;
   if(!cancelled&&compile(d.device(),entry,pipeline,result.diagnostic,
                           m==Method::Tiled?proposal.width():8,m==Method::Quad,stage)){
    trial=validate(m,run,cancelled);
    if(!trial.passed&&!cancelled){
     if(baseline_failed)trial.reason="original shader unavailable";
     else if(stage!=Fault::None)trial.fault=stage;
     else if(trial.reason!="no measured improvement")trial.fault=Fault::Mismatch;
    }
   }else{trial.reason="pipeline unavailable";trial.fault=Fault::Compile;}
   if((stage==Fault::Allocation||stage==Fault::Setup)&&!cancelled){
    trial.fault=stage;
    result.interrupt(stage,d.active());
   }
  };
  const auto direct=[&]{test(Method::Direct,"directCS",filters->direct_,result.direct);};
  const auto tiled=[&]{test(Method::Tiled,"tiledCS",filters->tiled_,result.tiled);};
  if(proposal.tiled_first){tiled();direct();}else{direct();tiled();}
  test(Method::Area,"areaCS",filters->area_,result.area);
  test(Method::Half,"halfCS",filters->half_,result.half);
  test(Method::Quad,"quadCS",filters->quad_,result.quad);
  if(cancelled||!d.active()){result.device_lost=!d.active();return result;}
  if(result.memory_deferred||result.setup_failed||result.device_lost)return result;

  if(filters->radeon_&&!result.admit_uma(read_uma_memory(d),d.active()))return result;
  // Each candidate has passed independent small reference images. Compare
  // those candidates again on representative workloads against CPU pixels.
  auto compete=[&](Race& race,Shape shape,std::array<Trial*,3> candidates){
   race.shape=shape;
   const auto src=fixture(shape,19);
   Bytes reference;
   const bool down=shape.dw<shape.w;
   if(!(down?upscale::area_resize(src,shape.w,shape.h,shape.dw,shape.dh,reference,true):
        upscale::alpha_linear_2x(src,shape.w,shape.h,reference)))return false;
   unsigned count=0;
   for(auto* trial:candidates)if(trial&&trial->passed)candidates[count++]=trial;
   if(!count)return true;
   for(unsigned i=0;i<count;++i)race.entries[i].method=candidates[i]->method;
   // One warmup followed by seven interleaved comparisons. Reverse order
   // on alternating rounds to avoid consistently favoring the first kernel.
   for(unsigned n=0;n<8;++n)for(unsigned k=0;k<count;++k){
    if(cancelled||!d.active())return false;
    // Rotate the center slot too when there are three competitors.
    const unsigned i=((n%2?count-1-k:k)+(count==3?n/2:0))%count;
    auto& trial=*candidates[i];
    if(!trial.passed)continue;
    Bytes pixels;
    double us=0;
    if(!execute_dx12_resize(d,filters->pipeline(trial.method),src,shape.w,shape.h,
          shape.dw,shape.dh,pixels,&us,&stage)||pixels!=reference){
     trial.fault=stage==Fault::None?Fault::Mismatch:stage;
     trial.passed=false;
     if(stage==Fault::Allocation||stage==Fault::Setup){result.interrupt(stage,d.active());return false;}
     trial.reason="benchmark dispatch or pixel mismatch";
    }else if(n)race.entries[i].elapsed[n-1]=us;
   }
   return true;
  };
  const std::array<Trial*,3> up{&result.direct,&result.tiled,&result.quad};
  const std::array<Trial*,3> down{&result.area,&result.half,nullptr};
  if(!compete(result.races[0],{129,97,258,194},up)||
     !compete(result.races[1],{512,288,1024,576},up)||
     !compete(result.races[2],{258,194,129,97},down)||
     !compete(result.races[3],{1024,576,512,288},down)||cancelled||!d.active()){result.device_lost=!d.active();return result;}

  // Recompute every choice after the largest fixture, since a later failure
  // disqualifies the same pipeline for smaller jobs as well.
  unsigned verified=0;
  for(auto* t:{&result.direct,&result.tiled,&result.area,&result.half,&result.quad})
   if(t->passed)verified|=bit(t->method);
  for(auto& race:result.races)race.finish(verified);
  const auto& compactEntries=result.races.front().entries;
  if(result.direct.passed&&result.tiled.passed&&compactEntries[0].complete()&&compactEntries[1].complete()){
   result.timing={7,compactEntries[1].wins(compactEntries[0]),compactEntries[0].median(),compactEntries[1].median()};
  }
  filters->area_ok_=result.area.passed;
  for(unsigned i=0;i<2;++i){
   filters->enlarge_[i]=result.races[i].winner;
   filters->halve_[i]=result.races[2+i].winner;
  }
  result.enlargement=filters->enlarge_[0];
  if(filters->radeon_&&!result.admit_uma(read_uma_memory(d),d.active()))return result;
  if(!proposal.skip_reuse&&!filters->conserving()){
   for(unsigned i=0;i<result.races.size();++i){
    const auto& race=result.races[i];
    if(race.winner==Method::Original)continue;
    auto& check=result.reuse[i];
    check=measure_dx12_reuse(d,filters->pipeline(race.winner),race.shape,cancelled);
    if(cancelled||!d.active()){result.device_lost=!d.active();return result;}
    if(check.setup_failed){result.interrupt(Fault::Setup,d.active());return result;}
    if(check.allocation_failed){result.interrupt(Fault::Allocation,d.active());return result;}
    if(check.invalid_fresh){
     for(auto* t:{&result.direct,&result.tiled,&result.area,&result.half,&result.quad})
      if(t->method==race.winner){
       t->passed=false;t->fault=Fault::Mismatch;t->reason="fresh resource pixel mismatch";
      }
     result.diagnostic+="Fresh output mismatch. All filters withheld.";
     result.races={};
     result.enlargement=Method::Original;
     return result;
    }
    if(check.failed){
     filters->reuse_.fill(false);
     break;
    }
    filters->reuse_[i]=check.faster();
   }
  }
  if(!proposal.skip_stream){
   result.vertices=sprites::measure_vertices(d,proposal.stream_first,cancelled);
   if(cancelled||!d.active()){result.device_lost=!d.active();return result;}
   if(result.vertices.allocation_failed){result.interrupt(Fault::Allocation,d.active());return result;}
   filters->live_ok_=result.vertices.complete();
   filters->stream_first_=result.vertices.faster();
   filters->reserve_=filters->live_ok_&&result.vertices.reserve;
  }
  if(verified||filters->live_ok_)result.filters=std::move(filters);
  }catch(const std::bad_alloc&){
   if(!cancelled)result.interrupt(Fault::Allocation,d.active());
  }
  return result;
 }
};
}
