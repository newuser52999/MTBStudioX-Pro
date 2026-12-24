#pragma once
#include "mtbx/production/stage_builder.hpp"
#include "mtb_uma_memory_manager.hpp"
#include <memory>
#include <utility>

namespace mtbx::production {
struct ResidentStage {
 Status status;
 std::shared_ptr<const StageBundle> bundle;
};

// Charge retained CPU vector payload against the caller's existing V9C pool.
// The reservation and manager survive until the last reader drops the bundle.
[[nodiscard]] inline ResidentStage prepare_resident_stage(
 const StageBuildSettings& settings,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager) {
 using namespace mtb::memory;
 const auto plan=plan_stage(settings);
 if(!plan.status) return {plan.status,{}};
 if(!manager) return {{Error::SharedMemoryDenied,"missing shared UMA manager"},{}};
 struct Reservation {
  std::shared_ptr<MtbUmaMemoryManager> pool;
  UmaAllocationIdentity key{};
  ~Reservation() {
   if(key.id!=0U) (void)pool->release_allocation(key.id,key.serial);
  }
 };
 struct Storage {
  Reservation charge; // destroyed after the bundle, including on exceptions
  StageBundle data;
 };
 auto owner=std::make_shared<Storage>();
 owner->charge.pool=std::move(manager);
 const auto reserved=owner->charge.pool->reserve_allocation(
  "V9E-stage",UmaDomain::CpuHost,EvictionPriority::CriticalPinned,plan.payload_bytes);
 if(!reserved) return {{Error::SharedMemoryDenied,"shared UMA reservation denied"},{}};
 owner->charge.key=reserved.value();
 auto result=prepare_stage(settings);
 if(!result.status) return {std::move(result.status),{}};
 // A vector implementation may have reserved more than requested.
 if(result.bundle.estimated_memory_bytes>plan.payload_bytes)
  return {{Error::MemoryBudgetExceeded,"retained storage exceeds UMA reservation"},{}};
 owner->data=std::move(result.bundle);
 return {{},std::shared_ptr<const StageBundle>(owner,&owner->data)};
}
} // namespace mtbx::production
