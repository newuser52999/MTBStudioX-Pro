#include "mtbx/production/stage_uma.hpp"
#include <array>
#include <barrier>
#include <atomic>
#include <iostream>
#include <thread>

int main() {
 using namespace mtbx::production;
 using namespace mtb::memory;
 StageBuildSettings s{};
 s.stage_id="terrain";
 s.scatter.requested_count=10;
 s.scatter.max_x=90.0;
 s.scatter.max_z=90.0;
 const auto plan=plan_stage(s);
 if(!plan.status||plan.payload_bytes==0U) return 1;
 auto pool=std::make_shared<MtbUmaMemoryManager>();
 if(prepare_resident_stage(s,{}).status.error!=Error::SharedMemoryDenied) return 2;
 if(prepare_resident_stage(s,pool).status.error!=Error::SharedMemoryDenied) return 3;
 UmaManagerConfig cfg{};
 cfg.platform.os_reserved_floor_bytes=cfg.platform.physical_ram_bytes-plan.payload_bytes;
 if(!pool->initialize(cfg)) return 4;
 auto bad=s;
 bad.terrain.octaves=0;
 if(prepare_resident_stage(bad,pool).status.error!=Error::TerrainGenerationFailed||
    pool->telemetry().active_allocations!=0U) return 5;
 bad=s;
 bad.scatter.min_spacing=-1.0;
 if(prepare_resident_stage(bad,pool).status.error!=Error::ScatterGenerationFailed||
    pool->telemetry().total_allocated_bytes!=0U) return 6;
 const auto gpu=pool->reserve_allocation("renderer",UmaDomain::GpuRender,EvictionPriority::High,1U);
 if(!gpu||prepare_resident_stage(s,pool).status.error!=Error::SharedMemoryDenied||
    pool->telemetry().total_allocated_bytes!=1U) return 7;
 if(!pool->release_allocation(gpu.value().id,gpu.value().serial)) return 8;
 std::array<ResidentStage,8> stages{};
 std::barrier start(8);
 {
  std::array<std::jthread,8> workers;
  for(std::size_t i=0;i<workers.size();++i)
   workers[i]=std::jthread([&,i]{ start.arrive_and_wait(); stages[i]=prepare_resident_stage(s,pool); });
 }
 std::shared_ptr<const StageBundle> reader;
 for(auto& stage:stages) {
  if(stage.status) {
   if(reader||!stage.bundle) return 9;
   reader=std::move(stage.bundle);
  } else if(stage.bundle||stage.status.error!=Error::SharedMemoryDenied) return 10;
 }
 if(!reader||reader->estimated_memory_bytes!=plan.payload_bytes||
    pool->telemetry().cpu_allocated_bytes!=plan.payload_bytes) return 11;
 if(pool->initialize(cfg)) return 12;
 // Hold one copy per reader. Concurrent teardown must release the charge once.
 std::array<std::shared_ptr<const StageBundle>,8> copies;
 copies.fill(reader);
 reader.reset();
 if(pool->telemetry().active_allocations!=1U) return 17;
 std::atomic<unsigned> errors{0U};
 {
  std::array<std::jthread,8> workers;
  for(std::size_t i=0;i<workers.size();++i)
   workers[i]=std::jthread([&,i]{
    start.arrive_and_wait();
    if(copies[i]->stage_id!="terrain") ++errors;
    copies[i].reset();
   });
 }
 if(errors.load()!=0U||pool->telemetry().cpu_allocated_bytes!=0U) return 18;
 if(pool->telemetry().active_allocations!=0U||!pool->initialize(cfg)) return 13;
 auto live=prepare_resident_stage(s,pool);
 if(!live.status||!live.bundle) return 14;
 std::weak_ptr<MtbUmaMemoryManager> weak=pool;
 pool.reset();
 if(weak.expired()) return 15;
 live.bundle.reset();
 if(!weak.expired()) return 16;
 std::cout<<"stage_uma_tests: 18 checks passed\n";
}
