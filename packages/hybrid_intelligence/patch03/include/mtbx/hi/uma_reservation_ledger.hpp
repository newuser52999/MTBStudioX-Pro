// MTBSTUDIOX PRO | Hybrid Intelligence | P0 Patch 03
// Isolated compatibility ledger: lifetime-safe UMA reservations with fence retirement.
// C++20, standard library only, zero CUDA. Not yet an adapter for the repository's
// authoritative IUmaLedger until that interface is recovered and compared.
#pragma once
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
namespace mtbx::hi::patch03 {
struct LedgerSnapshot { std::uint64_t capacity_bytes{0}, in_use_bytes{0}, pending_release_bytes{0}, peak_bytes{0}, rejected_reservations{0}, completed_fence{0}; std::size_t active_reservations{0}; };
namespace detail {
struct ReservationRecord { std::uint64_t bytes{0}, retire_fence{0}; bool release_requested{false}; };
struct LedgerState {
 explicit LedgerState(std::uint64_t capacity) noexcept : capacity_bytes(capacity) {}
 mutable std::mutex mutex{}; std::uint64_t capacity_bytes{0}, in_use_bytes{0}, pending_release_bytes{0}, peak_bytes{0}, rejected_reservations{0}, completed_fence{0}, next_id{1};
 std::unordered_map<std::uint64_t, ReservationRecord> records{};
};
}
class UmaReservationToken final {
public:
 UmaReservationToken() noexcept = default;
 UmaReservationToken(const UmaReservationToken&) = delete;
 UmaReservationToken& operator=(const UmaReservationToken&) = delete;
 UmaReservationToken(UmaReservationToken&& o) noexcept : state_(std::move(o.state_)), id_(std::exchange(o.id_,0u)), bytes_(std::exchange(o.bytes_,0u)) {}
 UmaReservationToken& operator=(UmaReservationToken&& o) noexcept { if(this!=&o){ (void)release_once(0u); state_=std::move(o.state_); id_=std::exchange(o.id_,0u); bytes_=std::exchange(o.bytes_,0u);} return *this; }
 ~UmaReservationToken() noexcept { (void)release_once(0u); }
 [[nodiscard]] bool active() const noexcept { return id_!=0u && static_cast<bool>(state_); }
 [[nodiscard]] std::uint64_t bytes() const noexcept { return bytes_; }
 [[nodiscard]] bool release_once(std::uint64_t fence) noexcept {
  if(!active()) return false; const auto state=state_; std::lock_guard<std::mutex> lock(state->mutex);
  const auto it=state->records.find(id_); if(it==state->records.end() || it->second.release_requested){ id_=0u; bytes_=0u; state_.reset(); return false; }
  auto& rec=it->second; rec.release_requested=true; rec.retire_fence=fence; state->pending_release_bytes+=rec.bytes;
  if(fence<=state->completed_fence){ state->in_use_bytes-=rec.bytes; state->pending_release_bytes-=rec.bytes; state->records.erase(it); }
  id_=0u; bytes_=0u; state_.reset(); return true;
 }
private:
 friend class UmaReservationLedger;
 UmaReservationToken(std::shared_ptr<detail::LedgerState> s,std::uint64_t id,std::uint64_t bytes) noexcept : state_(std::move(s)),id_(id),bytes_(bytes) {}
 std::shared_ptr<detail::LedgerState> state_{}; std::uint64_t id_{0},bytes_{0};
};
class UmaReservationLedger final {
public:
 explicit UmaReservationLedger(std::uint64_t capacity) : state_(std::make_shared<detail::LedgerState>(capacity)) {}
 UmaReservationLedger(const UmaReservationLedger&)=delete; UmaReservationLedger& operator=(const UmaReservationLedger&)=delete;
 UmaReservationLedger(UmaReservationLedger&&) noexcept=default; UmaReservationLedger& operator=(UmaReservationLedger&&) noexcept=default;
 [[nodiscard]] UmaReservationToken try_reserve(std::uint64_t bytes,const std::string&) {
  if(bytes==0u || !state_) return {}; std::lock_guard<std::mutex> lock(state_->mutex);
  if(bytes>std::numeric_limits<std::uint64_t>::max()-state_->in_use_bytes || state_->in_use_bytes+bytes>state_->capacity_bytes || state_->next_id==0u){ if(state_->rejected_reservations!=std::numeric_limits<std::uint64_t>::max()) ++state_->rejected_reservations; return {}; }
  const auto id=state_->next_id; state_->next_id=(id==std::numeric_limits<std::uint64_t>::max())?0u:id+1u;
  state_->records.emplace(id,detail::ReservationRecord{bytes,0u,false}); state_->in_use_bytes+=bytes;
  if(state_->in_use_bytes>state_->peak_bytes) state_->peak_bytes=state_->in_use_bytes; return UmaReservationToken{state_,id,bytes};
 }
 void complete_fence(std::uint64_t fence) noexcept {
  if(!state_) return; std::lock_guard<std::mutex> lock(state_->mutex); if(fence>state_->completed_fence) state_->completed_fence=fence;
  for(auto it=state_->records.begin();it!=state_->records.end();){ const auto& rec=it->second; if(rec.release_requested && rec.retire_fence<=state_->completed_fence){ state_->in_use_bytes-=rec.bytes; state_->pending_release_bytes-=rec.bytes; it=state_->records.erase(it);} else ++it; }
 }
 [[nodiscard]] LedgerSnapshot snapshot() const noexcept {
  if(!state_) return {}; std::lock_guard<std::mutex> lock(state_->mutex);
  return {state_->capacity_bytes,state_->in_use_bytes,state_->pending_release_bytes,state_->peak_bytes,state_->rejected_reservations,state_->completed_fence,state_->records.size()};
 }
private: std::shared_ptr<detail::LedgerState> state_;
};
}
