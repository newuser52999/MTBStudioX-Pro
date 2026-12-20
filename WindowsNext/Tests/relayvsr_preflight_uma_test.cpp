// Copyright 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.
// Build only with the actual reconciled ledger, not a replacement or stub.
#include "../Source/Core/relayvsr_job_plan.hpp"
#include "mtb_uma_memory_manager.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace mtb::upscale;
using namespace mtb::memory;
namespace {
unsigned checks{};
constexpr auto G=kBytesPerGiB;
void check(bool ok,const char* what) {
 ++checks;
 if(!ok){std::cerr<<"FAIL "<<what<<'\n';std::exit(EXIT_FAILURE);}
}
void expect(const MtbUmaMemoryManager& ledger,const std::vector<Model>& models,
 const Request& r,const RelayVsrLocalProfile& profile,bool ok,const char* what,
 unsigned width=1280,unsigned height=720,std::uint64_t frames=300,unsigned limit=16) {
 const auto before=ledger.telemetry();
 const auto result=preflight_relayvsr_window(ledger,models,r,profile,width,height,frames,limit);
 check(result.has_value()==ok,what);
 if(result) {
  check(result->peak_frames<=profile.max_window&&result->peak_frames<=limit&&
        result->peak_frames<=frames&&result->output_width==width*profile.scale&&
        result->output_height==height*profile.scale,"bounded plan");
 }
 const auto& after=ledger.telemetry();
 check(before.total_allocated_bytes==after.total_allocated_bytes&&
       before.active_allocations==after.active_allocations&&
       before.peak_allocated_bytes==after.peak_allocated_bytes&&
       before.eviction_count==after.eviction_count&&
       before.gpu_allocated_bytes==after.gpu_allocated_bytes,"ledger unchanged");
}
}
int main() {
 MtbUmaMemoryManager ledger;
 auto models=catalogue(),approved=models;
 Request req; req.id="relayvsr-x2";req.scale=2;req.external_enabled=true;
 req.device=Device::GPU;req.commercial_license_evidence=true;
 // Synthetic approved catalogue/evidence for policy tests ONLY.
 // No local files or real backend were approved/installed.
 for(auto& m:approved)if(m.id==req.id) {
  m.license=License::CommercialApproved;m.installed=true;m.ready=true;
  m.cpu=true;m.gpu=true;
 }
 const auto pair=*relayvsr_pair(2);
 RelayVsrLocalProfile profile{pair.dit_sha256,pair.vae_sha256,Device::GPU,
  1280,720,2,16,true,true,true,true,2*G,8*G};
 expect(ledger,approved,req,profile,false,"not initialized");
 check(static_cast<bool>(ledger.initialize({})),"reference initialization");
 expect(ledger,approved,req,profile,false,"reference estimates cannot authorize");
 UmaPlatformSnapshot snapshot{};
 snapshot.physical_estimated=false;snapshot.os_available_known=true;
 snapshot.os_available_ram_bytes=26*G;snapshot.live_gpu_budget_bytes=16*G;
 check(static_cast<bool>(ledger.update_platform_snapshot(snapshot)),"fixture live snapshot");
 expect(ledger,models,req,profile,false,"real default catalogue disabled/unknown");
 expect(ledger,approved,req,profile,true,"mock evidence and local GPU capability");
 auto not_ready=approved;
 for(auto& m:not_ready)if(m.id==req.id)m.ready=false;
 expect(ledger,not_ready,req,profile,false,"worker unavailable in existing registry");
 auto wrong_backend=approved;
 for(auto& m:wrong_backend)if(m.id==req.id)m.backend=Backend::NativeLSR;
 expect(ledger,wrong_backend,req,profile,false,"native backend is not RelayVSR");
 auto bad=req;bad.external_enabled=false;
 expect(ledger,approved,bad,profile,false,"disabled");
 bad=req;bad.commercial_license_evidence=false;
 expect(ledger,approved,bad,profile,false,"licence gate");
 bad=req;bad.id="relayvsr-x4";
 expect(ledger,approved,bad,profile,false,"wrong model ID");
 bad=req;bad.scale=4;
 expect(ledger,approved,bad,profile,false,"scale differs from selected ID");
 auto four=profile;four.scale=4;
 bad=req;bad.id="relayvsr-x4";bad.scale=4;
 four.dit_sha256="21303b3c5f9ab4e1fd3fe00df5dd2e0b343f0cf2e3d269e03a9872000a313a2e";
 four.vae_sha256="7b8b8c99275fd5c4501b0589cc7b4c4506456a5df83160ef4e207e147b30f714";
 auto mock_four=approved;
 for(auto& m:mock_four)if(m.id==bad.id){
  m.license=License::CommercialApproved;m.installed=true;m.ready=true;m.gpu=true;
 }
 expect(ledger,mock_four,bad,four,false,"4x incomplete primary-source digest evidence");
 bad=req;bad.scale=0;
 expect(ledger,approved,bad,profile,false,"scale rejected");
 bad=req;bad.device=Device::NPU;
 expect(ledger,approved,bad,profile,false,"NPU not offered");
 auto p=profile;p.dit_sha256="wrong";
 expect(ledger,approved,req,p,false,"DiT digest mismatch");
 p=profile;p.vae_sha256=pair.dit_sha256;
 expect(ledger,approved,req,p,false,"swapped role digest");
 p=profile;p.local_files_verified=false;
 expect(ledger,approved,req,p,false,"public metadata not local verification");
 p=profile;p.licences_approved=false;
 expect(ledger,approved,req,p,false,"licence evidence absent");
 p=profile;p.runtime_verified=false;
 expect(ledger,approved,req,p,false,"runtime probe absent");
 p=profile;p.peak_validated=false;
 expect(ledger,approved,req,p,false,"peak unvalidated");
 p=profile;p.width=1279;
 expect(ledger,approved,req,p,false,"width mismatch");
 p=profile;p.height=719;
 expect(ledger,approved,req,p,false,"height mismatch");
 p=profile;p.max_window=1;
 expect(ledger,approved,req,p,false,"invalid profile window");
 p=profile;p.max_window=2;
 expect(ledger,approved,req,p,true,"verified shorter window bound");
 expect(ledger,approved,req,profile,true,"single-frame tail",1280,720,1);
 expect(ledger,approved,req,profile,false,"no input frames",1280,720,0);
 expect(ledger,approved,req,profile,false,"invalid request window",1280,720,1,17);
 p=profile;p.peak_host_bytes=1;
 expect(ledger,approved,req,p,false,"staging lower bound");
 p=profile;p.peak_gpu_bytes=0;
 expect(ledger,approved,req,p,false,"GPU peak absent");
 p=profile;p.peak_host_bytes=10*G;p.peak_gpu_bytes=16*G;
 expect(ledger,approved,req,p,true,"exact total and GPU limits");
 ++p.peak_host_bytes;
 expect(ledger,approved,req,p,false,"one byte over total");
 p=profile;p.peak_gpu_bytes=16*G+1;
 expect(ledger,approved,req,p,false,"one byte over GPU");
 p=profile;p.peak_gpu_bytes=(std::numeric_limits<std::uint64_t>::max)();
 expect(ledger,approved,req,p,false,"overflow safe");
 // A real native CPU fallback is separately selected; this is an AI CPU profile
 // policy check with fixture evidence, not an executed RelayVSR CPU backend.
 auto cpu=profile;cpu.device=Device::CPU;cpu.peak_host_bytes=12*G;
 cpu.peak_gpu_bytes=0;auto cpu_req=req;cpu_req.device=Device::CPU;
 expect(ledger,approved,cpu_req,cpu,true,"verified fixture CPU AI profile");
 cpu.peak_gpu_bytes=1;expect(ledger,approved,cpu_req,cpu,false,"CPU requires no GPU");
 cpu.peak_gpu_bytes=0;
 snapshot.live_gpu_budget_bytes.reset();
 check(static_cast<bool>(ledger.update_platform_snapshot(snapshot)),"unknown GPU cap");
 expect(ledger,approved,req,profile,false,"unknown GPU budget");
 expect(ledger,approved,cpu_req,cpu,true,"CPU not tied to GPU budget");
 snapshot.live_gpu_budget_bytes=0;
 check(static_cast<bool>(ledger.update_platform_snapshot(snapshot)),"zero GPU cap");
 expect(ledger,approved,req,profile,false,"zero GPU budget");
 snapshot.live_gpu_budget_bytes=16*G;
 check(static_cast<bool>(ledger.update_platform_snapshot(snapshot)),"restore GPU cap");
 check(static_cast<bool>(ledger.track_allocation(1,"graphics",UmaDomain::GpuRender,
  EvictionPriority::CriticalPinned,9*G)),"existing graphics allocation");
 expect(ledger,approved,req,profile,false,"GPU cap already used");
 expect(ledger,approved,cpu_req,cpu,true,"CPU profile still fits");
 check(static_cast<bool>(ledger.track_allocation(2,"host",UmaDomain::CpuHost,
  EvictionPriority::CriticalPinned,6*G)),"existing host allocation");
 expect(ledger,approved,cpu_req,cpu,false,"combined pool exhausted");
 const auto serial=ledger.allocation_serial(1);
 check(serial&&static_cast<bool>(ledger.release_allocation(1,*serial)),"real owner release");
 expect(ledger,approved,req,profile,true,"live headroom restored");
 snapshot.os_available_ram_bytes=7*G;
 check(static_cast<bool>(ledger.update_platform_snapshot(snapshot)),"new OS pressure");
 expect(ledger,approved,req,profile,false,"OS pressure");
 expect(ledger,approved,cpu_req,cpu,false,"CPU also blocked by pressure");
 std::cout<<"PASS "<<checks<<" RelayVSR preflight and ledger checks\n";
}
