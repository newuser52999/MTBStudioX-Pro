#pragma once
// Fence-keyed GPU resource retirement.
//
// A resource that recorded GPU work still references may be released only
// once the queue's fence has completed the value signalled after that work
// was submitted. This queue holds each retired payload (for example a
// ComPtr<ID3D12Resource>) until then, and only then hands the matching
// allocation back to the existing UMA ledger (mtb::memory::MtbUmaMemoryManager).
// It keeps no byte counts of its own: the UMA manager stays the one ledger,
// and a retired resource keeps counting against the budget until the GPU is
// actually done with it.
//
// Fence values are the real ones: note_signalled() takes the value that
// ID3D12CommandQueue::Signal accepted, collect() takes
// ID3D12Fence::GetCompletedValue(). UINT64_MAX from GetCompletedValue means
// the device was removed; nothing is released on that value, because the
// owner must tear the device down first and then call release_all_after_idle().
//
// Portable (no Windows headers), so the ordering rules are tested on Linux;
// the Windows test drives it with a real D3D12 fence on WARP.

#include "mtb_uma_memory_manager.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace mtb::gpu {

// The UMA allocation a retired payload was tracked as.
struct UmaTicket {
    std::uint64_t allocation_id{0};
    std::uint64_t serial{0};
};

enum class RetireStatus : std::uint8_t {
    Accepted,
    NotSignalled,        // fence value 0, or above the last value the queue accepted
    DeviceLost,          // the queue has seen device removal; nothing new is accepted
    UnknownUmaTicket,    // the UMA manager has no live allocation with that id and serial
    DuplicateUmaTicket,  // the same allocation is already waiting to retire
};

enum class SignalStatus : std::uint8_t { Accepted, NotIncreasing, DeviceLost };

enum class CollectStatus : std::uint8_t {
    Ok,
    DeviceLost,             // completed value was UINT64_MAX; nothing released
    CompletedWentBackwards, // a fence never goes backwards; nothing released
    CompletedAheadOfSignal, // completed above anything signalled; nothing released
};

struct CollectResult {
    CollectStatus status{CollectStatus::Ok};
    std::size_t released{0};
    std::size_t uma_release_failures{0}; // payload was released, UMA record was not found
};

template <class Payload>
class FenceRetirementQueue {
public:
    FenceRetirementQueue() = default;
    FenceRetirementQueue(const FenceRetirementQueue&) = delete;
    FenceRetirementQueue& operator=(const FenceRetirementQueue&) = delete;
    FenceRetirementQueue(FenceRetirementQueue&&) = delete;
    FenceRetirementQueue& operator=(FenceRetirementQueue&&) = delete;

    // An owner that is destroyed with payloads still waiting has not waited
    // for the GPU. Releasing them here could free memory the GPU is still
    // reading, so they are deliberately leaked instead and counted.
    ~FenceRetirementQueue() {
        if (!pending_.empty()) {
            leaked_on_destroy_count() += pending_.size();
            parked().push_back(std::move(pending_));
        }
    }

    [[nodiscard]] SignalStatus note_signalled(std::uint64_t value) noexcept {
        if (device_lost_) return SignalStatus::DeviceLost;
        if (value == 0 || value <= last_signalled_ ||
            value == (std::numeric_limits<std::uint64_t>::max)())
            return SignalStatus::NotIncreasing;
        last_signalled_ = value;
        return SignalStatus::Accepted;
    }

    // Retire `payload` once the fence completes `fence_value`. The work that
    // last used the resource must have been submitted before that value was
    // signalled. On refusal the payload is handed back untouched.
    [[nodiscard]] RetireStatus retire(std::uint64_t fence_value, Payload& payload,
                                      std::optional<UmaTicket> uma,
                                      const memory::MtbUmaMemoryManager* ledger) {
        if (device_lost_) return RetireStatus::DeviceLost;
        if (fence_value == 0 || fence_value > last_signalled_) return RetireStatus::NotSignalled;
        if (uma) {
            if (!ledger) return RetireStatus::UnknownUmaTicket;
            const auto serial = ledger->allocation_serial(uma->allocation_id);
            if (!serial || *serial != uma->serial) return RetireStatus::UnknownUmaTicket;
            for (const auto& e : pending_)
                if (e.uma && e.uma->allocation_id == uma->allocation_id)
                    return RetireStatus::DuplicateUmaTicket;
        }
        pending_.push_back(Entry{fence_value, next_order_++, std::move(payload), uma});
        return RetireStatus::Accepted;
    }

    // Release every payload whose fence value has completed, oldest fence first,
    // then return its allocation to the UMA ledger.
    CollectResult collect(std::uint64_t completed, memory::MtbUmaMemoryManager* ledger) {
        CollectResult r{};
        // Once removal is seen, later completed values are not trusted either.
        if (device_lost_ || completed == (std::numeric_limits<std::uint64_t>::max)()) {
            device_lost_ = true;
            r.status = CollectStatus::DeviceLost;
            return r;
        }
        if (completed < last_completed_) { r.status = CollectStatus::CompletedWentBackwards; return r; }
        if (completed > last_signalled_) { r.status = CollectStatus::CompletedAheadOfSignal; return r; }
        last_completed_ = completed;
        release_where([completed](const Entry& e) { return e.fence_value <= completed; }, ledger, r);
        return r;
    }

    // After the owner has waited the queue idle (every signalled value
    // completed), or torn the device down after removal, release everything.
    // Refused (returns nullopt) while signalled work may still be running.
    std::optional<CollectResult> release_all_after_idle(std::uint64_t completed,
                                                        memory::MtbUmaMemoryManager* ledger,
                                                        bool device_torn_down = false) {
        const bool idle = completed != (std::numeric_limits<std::uint64_t>::max)() &&
                          completed >= last_signalled_ && completed >= last_completed_;
        if (!idle && !(device_lost_ && device_torn_down)) return std::nullopt;
        if (idle) last_completed_ = completed;
        CollectResult r{};
        release_where([](const Entry&) { return true; }, ledger, r);
        return r;
    }

    [[nodiscard]] std::size_t pending() const noexcept { return pending_.size(); }
    [[nodiscard]] std::uint64_t last_signalled() const noexcept { return last_signalled_; }
    [[nodiscard]] std::uint64_t last_completed() const noexcept { return last_completed_; }
    [[nodiscard]] bool device_lost() const noexcept { return device_lost_; }
    [[nodiscard]] std::optional<std::uint64_t> oldest_pending_fence() const noexcept {
        if (pending_.empty()) return std::nullopt;
        std::uint64_t v = pending_.front().fence_value;
        for (const auto& e : pending_) v = (std::min)(v, e.fence_value);
        return v;
    }
    static std::size_t& leaked_on_destroy_count() noexcept {
        static std::size_t count = 0;
        return count;
    }

private:
    struct Entry {
        std::uint64_t fence_value;
        std::uint64_t order;
        Payload payload;
        std::optional<UmaTicket> uma;
    };

    // Never freed, not even at exit: process teardown must not run payload
    // destructors after the device is gone. Reachable, so not reported as a leak.
    static std::vector<std::vector<Entry>>& parked() {
        static auto* store = new std::vector<std::vector<Entry>>();
        return *store;
    }

    template <class Pred>
    void release_where(Pred due, memory::MtbUmaMemoryManager* ledger, CollectResult& r) {
        std::vector<Entry> ready;
        std::vector<Entry> keep;
        ready.reserve(pending_.size());
        keep.reserve(pending_.size());
        for (auto& e : pending_) (due(e) ? ready : keep).push_back(std::move(e));
        pending_ = std::move(keep);
        std::stable_sort(ready.begin(), ready.end(), [](const Entry& a, const Entry& b) {
            return a.fence_value != b.fence_value ? a.fence_value < b.fence_value : a.order < b.order;
        });
        for (auto& e : ready) {
            { Payload released = std::move(e.payload); static_cast<void>(released); }
            ++r.released;
            if (e.uma) {
                if (!ledger || !ledger->release_allocation(e.uma->allocation_id, e.uma->serial))
                    ++r.uma_release_failures;
            }
        }
    }

    std::vector<Entry> pending_{};
    std::uint64_t last_signalled_{0};
    std::uint64_t last_completed_{0};
    std::uint64_t next_order_{0};
    bool device_lost_{false};
};

} // namespace mtb::gpu
