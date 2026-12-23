// MTBSTUDIOX PRO | Hybrid Intelligence | P0 Patch 03
// Isolated compatibility ledger: lifetime-safe UMA reservations with fence retirement.
// C++20, standard library only, zero CUDA. Not yet an adapter for the repository's
// authoritative IUmaLedger until that interface is recovered and compared.
#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
namespace mtbx::hi::patch03 {
struct LedgerSnapshot {
    std::uint64_t capacity_bytes{0};
    std::uint64_t in_use_bytes{0};
    std::uint64_t pending_release_bytes{0};
    std::uint64_t peak_bytes{0};
    std::uint64_t rejected_reservations{0};
    std::uint64_t completed_fence{0};
    std::size_t active_reservations{0};
};
namespace detail {
struct ReservationRecord {
    std::uint64_t bytes{0};
    std::uint64_t retire_fence{0};
    bool release_requested{false};
};
struct LedgerState {
    explicit LedgerState(std::uint64_t capacity) noexcept : capacity_bytes(capacity) {}
    mutable std::mutex mutex{};
    std::uint64_t capacity_bytes{0};
    std::uint64_t in_use_bytes{0};
    std::uint64_t pending_release_bytes{0};
    std::uint64_t peak_bytes{0};
    std::uint64_t rejected_reservations{0};
    std::uint64_t completed_fence{0};
    std::uint64_t next_id{1};
    std::unordered_map<std::uint64_t, ReservationRecord> records{};
};
}
class UmaReservationLedger;
class UmaReservationToken final {
public:
    UmaReservationToken() noexcept = default;
    UmaReservationToken(const UmaReservationToken&) = delete;
    UmaReservationToken& operator=(const UmaReservationToken&) = delete;
    UmaReservationToken(UmaReservationToken&& other) noexcept
        : state_(std::move(other.state_)),
          id_(std::exchange(other.id_, 0u)),
          bytes_(std::exchange(other.bytes_, 0u)) {}
    UmaReservationToken& operator=(UmaReservationToken&& other) noexcept {
        if (this != &other) {
            (void)release_once(0u);
            state_ = std::move(other.state_);
            id_ = std::exchange(other.id_, 0u);
            bytes_ = std::exchange(other.bytes_, 0u);
        }
        return *this;
    }
    ~UmaReservationToken() noexcept { (void)release_once(0u); }
    [[nodiscard]] bool active() const noexcept {
        return id_ != 0u && static_cast<bool>(state_);
    }
    [[nodiscard]] std::uint64_t bytes() const noexcept { return bytes_; }
    [[nodiscard]] bool release_once(std::uint64_t retire_fence) noexcept {
        if (!active()) {
            return false;
        }
        const auto state = state_;
        std::lock_guard<std::mutex> lock(state->mutex);
        const auto it = state->records.find(id_);
        if (it == state->records.end() || it->second.release_requested) {
            id_ = 0u;
            bytes_ = 0u;
            state_.reset();
            return false;
        }
        auto& record = it->second;
        record.release_requested = true;
        record.retire_fence = retire_fence;
        state->pending_release_bytes += record.bytes;
        if (retire_fence <= state->completed_fence) {
            state->in_use_bytes -= record.bytes;
            state->pending_release_bytes -= record.bytes;
            state->records.erase(it);
        }
        id_ = 0u;
        bytes_ = 0u;
        state_.reset();
        return true;
    }
private:
    friend class UmaReservationLedger;
    UmaReservationToken(std::shared_ptr<detail::LedgerState> state,
                        std::uint64_t id, std::uint64_t bytes) noexcept
        : state_(std::move(state)), id_(id), bytes_(bytes) {}
    std::shared_ptr<detail::LedgerState> state_{};
    std::uint64_t id_{0};
    std::uint64_t bytes_{0};
};
class UmaReservationLedger final {
public:
    explicit UmaReservationLedger(std::uint64_t capacity_bytes)
        : state_(std::make_shared<detail::LedgerState>(capacity_bytes)) {}
    UmaReservationLedger(const UmaReservationLedger&) = delete;
    UmaReservationLedger& operator=(const UmaReservationLedger&) = delete;
    UmaReservationLedger(UmaReservationLedger&&) noexcept = default;
    UmaReservationLedger& operator=(UmaReservationLedger&&) noexcept = default;
    [[nodiscard]] UmaReservationToken try_reserve(
        std::uint64_t bytes, const std::string& /*owner*/) {
        if (bytes == 0u || !state_) {
            return {};
        }
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (bytes > std::numeric_limits<std::uint64_t>::max() - state_->in_use_bytes ||
            state_->in_use_bytes + bytes > state_->capacity_bytes || state_->next_id == 0u) {
            if (state_->rejected_reservations != std::numeric_limits<std::uint64_t>::max()) {
                ++state_->rejected_reservations;
            }
            return {};
        }
        const std::uint64_t id = state_->next_id;
        if (state_->next_id == std::numeric_limits<std::uint64_t>::max()) {
            state_->next_id = 0u;
        } else {
            ++state_->next_id;
        }
        state_->records.emplace(id, detail::ReservationRecord{bytes, 0u, false});
        state_->in_use_bytes += bytes;
        if (state_->in_use_bytes > state_->peak_bytes) {
            state_->peak_bytes = state_->in_use_bytes;
        }
        return UmaReservationToken{state_, id, bytes};
    }
    void complete_fence(std::uint64_t fence) noexcept {
        if (!state_) {
            return;
        }
        std::lock_guard<std::mutex> lock(state_->mutex);
        if (fence > state_->completed_fence) {
            state_->completed_fence = fence;
        }
        for (auto it = state_->records.begin(); it != state_->records.end();) {
            const auto& record = it->second;
            if (record.release_requested && record.retire_fence <= state_->completed_fence) {
                state_->in_use_bytes -= record.bytes;
                state_->pending_release_bytes -= record.bytes;
                it = state_->records.erase(it);
            } else {
                ++it;
            }
        }
    }
    [[nodiscard]] LedgerSnapshot snapshot() const noexcept {
        if (!state_) {
            return {};
        }
        std::lock_guard<std::mutex> lock(state_->mutex);
        return LedgerSnapshot{state_->capacity_bytes, state_->in_use_bytes,
            state_->pending_release_bytes, state_->peak_bytes,
            state_->rejected_reservations, state_->completed_fence,
            state_->records.size()};
    }
private:
    std::shared_ptr<detail::LedgerState> state_;
};
}
