// MTBSTUDIOX PRO | Hybrid Intelligence | P0 Patch 03 hardened revision
// Bounded metadata, opaque move-only handles, generation checks, authoritative fences.
// C++20, ISO standard library only, zero CUDA. Compatibility ledger, not yet wired to IUmaLedger.
#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>
namespace mtbx::hi::patch03 {
enum class RetirementPolicy : std::uint8_t { Immediate = 0, FenceTracked = 1 };
struct LedgerSnapshot {
 std::uint64_t capacity_bytes{0}, in_use_bytes{0}, pending_release_bytes{0}, peak_bytes{0}, rejected_reservations{0}, completed_fence{0};
 std::size_t active_reservations{0};
}
;
namespace detail {
struct ReservationRecord {
 std::uint64_t generation{0}, bytes{0}, retire_fence{0};
 bool active{false}, release_requested{false}, exhausted{false};
};
struct LedgerState {
 LedgerState(std::uint64_t capacity, std::size_t max_records) : capacity_bytes(capacity), records(max_records) {}
 mutable std::mutex mutex{};
 std::uint64_t capacity_bytes{0}, in_use_bytes{0}, pending_release_bytes{0}, peak_bytes{0}, rejected_reservations{0}, completed_fence{0};
 std::vector<ReservationRecord> records{};
};
}
class UmaReservationLedger;
class UmaReservationToken final {
public:
 UmaReservationToken() noexcept = default;
 UmaReservationToken(const UmaReservationToken&) = delete;
 UmaReservationToken& operator=(const UmaReservationToken&) = delete;
 UmaReservationToken(UmaReservationToken&& other) noexcept
  : state_(std::move(other.state_)), slot_(std::exchange(other.slot_, invalid_slot)),
    generation_(std::exchange(other.generation_, 0u)), bytes_(std::exchange(other.bytes_, 0u)), policy_(other.policy_) {}
 UmaReservationToken& operator=(UmaReservationToken&& other) noexcept {
  if (this != &other) {
   abandon_noexcept(); state_ = std::move(other.state_);
   slot_ = std::exchange(other.slot_, invalid_slot);
   generation_ = std::exchange(other.generation_, 0u);
   bytes_ = std::exchange(other.bytes_, 0u); policy_ = other.policy_;
  }
  return *this;
 }
 ~UmaReservationToken() noexcept { abandon_noexcept(); }
 [[nodiscard]] bool active() const noexcept { return state_ != nullptr && slot_ != invalid_slot && generation_ != 0u; }
 [[nodiscard]] std::uint64_t bytes() const noexcept { return bytes_; }
 // GPU/NPU: pass the authoritative last-use fence. CPU-only: pass zero.
 [[nodiscard]] bool release_once(std::uint64_t last_use_fence) {
  if (!active()) return false;
  const auto state = state_;
  std::lock_guard<std::mutex> lock(state->mutex);
  if (slot_ >= state->records.size()) { clear_handle(); return false; }
  auto& record = state->records[slot_];
  if (!record.active || record.generation != generation_ || record.bytes != bytes_ || record.release_requested) {
   clear_handle(); return false;
  }
  record.release_requested = true;
  record.retire_fence = last_use_fence;
  state->pending_release_bytes += record.bytes; // bounded by in_use_bytes <= capacity
  if (record.retire_fence <= state->completed_fence) retire_record(record, *state);
  clear_handle();
  return true;
 }
private:
 friend class UmaReservationLedger;
 static constexpr std::size_t invalid_slot = std::numeric_limits<std::size_t>::max();
 UmaReservationToken(std::shared_ptr<detail::LedgerState> state, std::size_t slot,
                     std::uint64_t generation, std::uint64_t bytes, RetirementPolicy policy) noexcept
  : state_(std::move(state)), slot_(slot), generation_(generation), bytes_(bytes), policy_(policy) {}
 static void retire_record(detail::ReservationRecord& record, detail::LedgerState& state) noexcept {
  state.in_use_bytes -= record.bytes; state.pending_release_bytes -= record.bytes;
  record.bytes = 0u; record.retire_fence = 0u; record.active = false; record.release_requested = false;
 }
 void clear_handle() noexcept { slot_ = invalid_slot; generation_ = 0u; bytes_ = 0u; state_.reset(); }
 void abandon_noexcept() noexcept {
  if (!active()) return;
  try {
   // A forgotten asynchronous lease is quarantined, never released at an assumed fence.
   (void)release_once(policy_ == RetirementPolicy::Immediate ? 0u : std::numeric_limits<std::uint64_t>::max());
  } catch (...) { state_.reset(); slot_ = invalid_slot; generation_ = 0u; bytes_ = 0u; }
 }
 std::shared_ptr<detail::LedgerState> state_{};
 std::size_t slot_{invalid_slot};
 std::uint64_t generation_{0}, bytes_{0};
 RetirementPolicy policy_{RetirementPolicy::Immediate};
};
static_assert(!std::is_copy_constructible_v<UmaReservationToken>);
static_assert(std::is_nothrow_move_constructible_v<UmaReservationToken>);
class UmaReservationLedger final {
public:
 explicit UmaReservationLedger(std::uint64_t capacity_bytes, std::size_t max_outstanding = 4096u)
  : state_(std::make_shared<detail::LedgerState>(capacity_bytes, max_outstanding)) {}
 UmaReservationLedger(const UmaReservationLedger&) = delete;
 UmaReservationLedger& operator=(const UmaReservationLedger&) = delete;
 UmaReservationLedger(UmaReservationLedger&&) noexcept = default;
 UmaReservationLedger& operator=(UmaReservationLedger&&) noexcept = default;
 [[nodiscard]] UmaReservationToken try_reserve(std::uint64_t bytes, std::string_view,
                                                RetirementPolicy policy = RetirementPolicy::Immediate) {
  if (bytes == 0u || state_ == nullptr) return {};
  std::lock_guard<std::mutex> lock(state_->mutex);
  if (bytes > std::numeric_limits<std::uint64_t>::max() - state_->in_use_bytes ||
      state_->in_use_bytes + bytes > state_->capacity_bytes) { reject(*state_); return {}; }
  for (std::size_t i = 0; i < state_->records.size(); ++i) {
   auto& record = state_->records[i];
   if (record.active || record.exhausted) continue;
   if (record.generation == std::numeric_limits<std::uint64_t>::max()) { record.exhausted = true; continue; }
   const std::uint64_t next_generation = record.generation + 1u;
   record.generation = next_generation; record.bytes = bytes; record.retire_fence = 0u;
   record.active = true; record.release_requested = false;
   state_->in_use_bytes += bytes;
   if (state_->in_use_bytes > state_->peak_bytes) state_->peak_bytes = state_->in_use_bytes;
   return UmaReservationToken{state_, i, next_generation, bytes, policy};
  }
  reject(*state_); return {};
 }
 void complete_fence(std::uint64_t completed_fence) {
  if (state_ == nullptr) return;
  std::lock_guard<std::mutex> lock(state_->mutex);
  if (completed_fence > state_->completed_fence) state_->completed_fence = completed_fence;
  for (auto& record : state_->records) {
   if (record.active && record.release_requested && record.retire_fence <= state_->completed_fence)
    UmaReservationToken::retire_record(record, *state_);
  }
 }
 [[nodiscard]] LedgerSnapshot snapshot() const {
  if (state_ == nullptr) return {};
  std::lock_guard<std::mutex> lock(state_->mutex);
  std::size_t active = 0u;
  for (const auto& record : state_->records) if (record.active) ++active;
  return LedgerSnapshot{state_->capacity_bytes, state_->in_use_bytes, state_->pending_release_bytes,
   state_->peak_bytes, state_->rejected_reservations, state_->completed_fence, active};
 }
private:
 static void reject(detail::LedgerState& state) noexcept {
  if (state.rejected_reservations != std::numeric_limits<std::uint64_t>::max()) ++state.rejected_reservations;
 }
 std::shared_ptr<detail::LedgerState> state_{};
};
} // namespace mtbx::hi::patch03
