#pragma once
#include "dx12_resize_execute.hpp"
#include "intelligence/gpu_experiment.hpp"
#include <chrono>

namespace mtb {
// Measure the whole synchronous resize including allocations, copies, queue
// wait, readback and cleanup. Generate and verify pixels outside the timer.
inline ai::v2::gpu::ReuseCheck measure_dx12_reuse(
 Dx12Device& device,const Dx12ResizePipeline& pipeline,ai::v2::gpu::Shape s,
 const std::atomic<bool>& cancelled){
 using namespace ai::v2::gpu;
 using Clock=std::chrono::steady_clock;
 ReuseCheck result;
 if(!Dx12ResizeSession::cacheable(s.w,s.h,s.dw,s.dh))return result;
 Dx12ResizeSession session;
 for(unsigned n=0;n<8;++n){
  if(cancelled||!device.active())return {};
  // The source changes every round. Repeatedly reading stale GPU memory
  // must fail even if the dimensions and the pipeline never change.
  const auto source=fixture(s,51+n);
  Bytes expected;
  if(!(s.dw<s.w?upscale::area_resize(source,s.w,s.h,s.dw,s.dh,expected,true):
       upscale::alpha_linear_2x(source,s.w,s.h,expected)))return {};
  for(unsigned pass=0;pass<2;++pass){
   if(cancelled||!device.active())return {};
   const bool reuse=(n+pass)%2!=0;
   Bytes output;
   bool hit=false;
   Fault fault=Fault::None;
   const auto begin=Clock::now();
   const bool ok=reuse?session.run(device,pipeline,source,s.w,s.h,s.dw,s.dh,output,nullptr,&fault,&hit):
     execute_dx12_resize(device,pipeline,source,s.w,s.h,s.dw,s.dh,output,nullptr,&fault);
   const auto elapsed=std::chrono::duration<double,std::micro>(Clock::now()-begin).count();
   if(!ok||expected!=output||(reuse&&hit!=(n!=0))){
    // A fresh-path failure invalidates timing too. Only a specific reuse
    // failure is grounds to disable the optimization across restarts.
    result.allocation_failed=!ok&&fault==Fault::Allocation;
    result.setup_failed=!ok&&fault==Fault::Setup;
    result.failed=reuse&&!result.allocation_failed&&!result.setup_failed;
    result.invalid_fresh=!reuse&&ok&&expected!=output;
    return result;
   }
   if(n){
    (reuse?result.retained:result.fresh).elapsed[n-1]=elapsed;
    if(hit)++result.hits;
   }
  }
 }
 return result;
}
}
