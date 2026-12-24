#pragma once
#include "mtbx/production/stage_builder.hpp"
#include "mtb_uma_memory_manager.hpp"
#include <memory>
#include <utility>

namespace mtbx::production {
namespace detail {
// Order matters. The payload must die before returning the charge to V9C.
template<class T>
struct StageStorage {
 struct Charge {
  std::shared_ptr<mtb::memory::MtbUmaMemoryManager> pool;
  mtb::memory::UmaAllocationIdentity key{};
  Charge()=default;
  Charge(const Charge&)=delete;
  Charge& operator=(const Charge&)=delete;
  ~Charge() {
   if(key.id!=0U) (void)pool->release_allocation(key.id,key.serial);
  }
 } charge;
 T data;
 static std::shared_ptr<StageStorage> reserve(
  std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager,const char* tag,std::uint64_t bytes) {
  using namespace mtb::memory;
  if(!manager) return {};
  auto owner=std::make_shared<StageStorage>();
  owner->charge.pool=std::move(manager);
  const auto reserved=owner->charge.pool->reserve_allocation(
   tag,UmaDomain::CpuHost,EvictionPriority::CriticalPinned,bytes);
  if(!reserved) return {};
  owner->charge.key=reserved.value();
  return owner;
 }
};
} // namespace detail

struct ResidentStage {
 Status status;
 std::shared_ptr<const StageBundle> bundle;
};

// Charge retained CPU vector payload against the caller's existing V9C pool.
// The reservation and manager survive until the last reader drops the bundle.
[[nodiscard]] inline ResidentStage prepare_resident_stage(
 const StageBuildSettings& settings,
 std::shared_ptr<mtb::memory::MtbUmaMemoryManager> manager) {
 const auto plan=plan_stage(settings);
 if(!plan.status) return {plan.status,{}};
 if(!manager) return {{Error::SharedMemoryDenied,"missing shared UMA manager"},{}};
 auto owner=detail::StageStorage<StageBundle>::reserve(std::move(manager),"V9E-stage",plan.payload_bytes);
 if(!owner) return {{Error::SharedMemoryDenied,"shared UMA reservation denied"},{}};
 auto result=prepare_stage(settings);
 if(!result.status) return {std::move(result.status),{}};
 // A vector implementation may have reserved more than requested.
 if(result.bundle.estimated_memory_bytes>plan.payload_bytes)
  return {{Error::MemoryBudgetExceeded,"retained storage exceeds UMA reservation"},{}};
 owner->data=std::move(result.bundle);
 return {{},std::shared_ptr<const StageBundle>(owner,&owner->data)};
}
} // namespace mtbx::production
