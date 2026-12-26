#pragma once
#include "gpu_fence_retirement.hpp"
#include <cmath>

namespace mtb::graphics {
inline unsigned preview_side(unsigned side, float scale) noexcept {
    if (!side || side > 16384 || !std::isfinite(scale) || scale <= 0 || scale > 1) return 0;
    return (std::max)(1u, unsigned(std::floor(double(side) * scale + 0.5)));
}

// One preview owns this ledger. The supplied cap is remaining process headroom,
// so the old target is counted by DXGI and only the *new* bytes need admission.
template<class Resource>
class PreviewTargetBudget {
    memory::MtbUmaMemoryManager ledger_;
    std::optional<gpu::UmaTicket> active_, candidate_;
    bool initialized_ = false;
    std::uint64_t next_ = 1;
public:
    // A single ledger for linear scene, temporal history and ray tracing resources.
    // Only the owner may return a ticket, after the last submitted frame completes.
    bool reserve_group(memory::UmaPlatformSnapshot snapshot, std::uint64_t bytes,
                       const char* tag, std::optional<gpu::UmaTicket>& ticket) {
        if (ticket || !tag || !bytes || !snapshot.live_gpu_budget_bytes ||
            !snapshot.os_available_known || bytes > snapshot.os_available_ram_bytes ||
            bytes > *snapshot.live_gpu_budget_bytes) return false;
        const auto cap = memory::checked_add_u64(*snapshot.live_gpu_budget_bytes, live_bytes());
        if (!cap) return false;
        snapshot.live_gpu_budget_bytes = *cap;
        // Do not assume that GPU allocations are resident in the host sample.
        if (!initialized_) {
            memory::UmaManagerConfig config{};
            config.platform = snapshot;
            if (!ledger_.initialize(config)) return false;
            initialized_ = true;
        } else if (!ledger_.update_platform_snapshot(snapshot)) return false;
        if (!ledger_.track_allocation(next_, tag, memory::UmaDomain::GpuRender,
                                      memory::EvictionPriority::CriticalPinned, bytes)) return false;
        ticket = gpu::UmaTicket{next_, *ledger_.allocation_serial(next_)};
        ++next_;
        return true;
    }
    bool release_group(std::optional<gpu::UmaTicket>& ticket, std::uint64_t signal, std::uint64_t completed) {
        if (!ticket || completed == UINT64_MAX || signal != completed ||
            !ledger_.release_allocation(ticket->allocation_id, ticket->serial)) return false;
        ticket.reset();
        return true;
    }
    bool reserve(memory::UmaPlatformSnapshot snapshot, std::uint64_t bytes) {
        return reserve_group(snapshot, bytes, "HDR preview", candidate_);
    }
    void cancel() {
        if (candidate_) {
            (void)ledger_.release_allocation(candidate_->allocation_id, candidate_->serial);
            candidate_.reset();
        }
    }
    // The viewport waits after each submission. Never replace a target on
    // timeout or device loss. Old includes the final reference after the swap.
    bool commit(Resource& old, std::uint64_t signal, std::uint64_t completed) {
        if (!candidate_) return false;
        if (active_) {
            // Every previous retirement was collected synchronously. A new
            // viewport can start at fence 1 again, so never compare fence
            // values across independent swap-chain lifetimes.
            gpu::FenceRetirementQueue<Resource> queue;
            if (!signal && !completed) { cancel(); return false; }
            if (!signal || completed != signal ||
                queue.note_signalled(signal) != gpu::SignalStatus::Accepted ||
                queue.retire(signal, old, active_, &ledger_) != gpu::RetireStatus::Accepted) return false;
            auto result = queue.collect(completed, &ledger_);
            if (result.released != 1 || result.uma_release_failures) return false;
        }
        active_ = candidate_;
        candidate_.reset();
        return true;
    }
    void reset_after_fence() {
        cancel();
        if (active_) (void)ledger_.release_allocation(active_->allocation_id, active_->serial);
        active_.reset();
    }
    std::uint64_t live_bytes() const { return ledger_.telemetry().gpu_allocated_bytes; }
};
}
