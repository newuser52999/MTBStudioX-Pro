// Fence-keyed retirement: ordering, refusal and UMA hand-back rules.
#include "../Source/Core/preview_target_budget.hpp"

#include <cstdio>
#include <limits>
#include <memory>
#include <vector>

namespace {
int failures = 0;
int checks = 0;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

namespace mem = mtb::memory;
using mtb::gpu::CollectStatus;
using mtb::gpu::FenceRetirementQueue;
using mtb::gpu::RetireStatus;
using mtb::gpu::SignalStatus;
using mtb::gpu::UmaTicket;

constexpr std::uint64_t kMax = (std::numeric_limits<std::uint64_t>::max)();

// Payload that records the order it is destroyed in.
struct Probe {
    std::shared_ptr<std::vector<int>> log;
    int id{0};
    Probe() = default;
    Probe(std::shared_ptr<std::vector<int>> l, int i) : log(std::move(l)), id(i) {}
    Probe(Probe&& o) noexcept : log(std::move(o.log)), id(o.id) { o.log.reset(); }
    Probe& operator=(Probe&& o) noexcept {
        if (this != &o) { reset(); log = std::move(o.log); id = o.id; o.log.reset(); }
        return *this;
    }
    Probe(const Probe&) = delete;
    Probe& operator=(const Probe&) = delete;
    ~Probe() { reset(); }
    void reset() { if (log) { log->push_back(id); log.reset(); } }
};

void init(mem::MtbUmaMemoryManager& m) {
    mem::UmaManagerConfig cfg{};
    CHECK(static_cast<bool>(m.initialize(cfg)));
}

UmaTicket track(mem::MtbUmaMemoryManager& m, std::uint64_t id, std::uint64_t bytes) {
    CHECK(static_cast<bool>(m.track_allocation(id, "t", mem::UmaDomain::GpuRender,
                                               mem::EvictionPriority::Normal, bytes)));
    return UmaTicket{id, m.allocation_serial(id).value_or(0)};
}

void releases_only_completed_values_in_fence_order() {
    auto log = std::make_shared<std::vector<int>>();
    mem::MtbUmaMemoryManager uma; init(uma);
    const auto a = track(uma, 1, 100), b = track(uma, 2, 200), c = track(uma, 3, 300);
    FenceRetirementQueue<Probe> q;
    CHECK(q.note_signalled(1) == SignalStatus::Accepted);
    CHECK(q.note_signalled(2) == SignalStatus::Accepted);
    CHECK(q.note_signalled(5) == SignalStatus::Accepted);
    Probe pc(log, 3), pa(log, 1), pb(log, 2);
    CHECK(q.retire(5, pc, c, &uma) == RetireStatus::Accepted);
    CHECK(q.retire(1, pa, a, &uma) == RetireStatus::Accepted);
    CHECK(q.retire(2, pb, b, &uma) == RetireStatus::Accepted);
    CHECK(log->empty());
    CHECK(q.oldest_pending_fence() == std::optional<std::uint64_t>(1));
    // Still counted against the budget until the GPU is done.
    CHECK(uma.telemetry().gpu_allocated_bytes == 600);

    auto r = q.collect(0, &uma);
    CHECK(r.status == CollectStatus::Ok && r.released == 0);
    r = q.collect(2, &uma);
    CHECK(r.status == CollectStatus::Ok && r.released == 2 && r.uma_release_failures == 0);
    CHECK((*log == std::vector<int>{1, 2}));
    CHECK(uma.telemetry().gpu_allocated_bytes == 300);
    CHECK(q.pending() == 1);
    r = q.collect(4, &uma);
    CHECK(r.released == 0 && q.pending() == 1);
    r = q.collect(5, &uma);
    CHECK(r.released == 1 && (*log == std::vector<int>{1, 2, 3}));
    CHECK(uma.telemetry().gpu_allocated_bytes == 0 && uma.allocations().empty());
    CHECK(q.pending() == 0 && !q.oldest_pending_fence());
}

void same_fence_keeps_submission_order() {
    auto log = std::make_shared<std::vector<int>>();
    FenceRetirementQueue<Probe> q;
    CHECK(q.note_signalled(3) == SignalStatus::Accepted);
    for (int i = 0; i < 4; ++i) { Probe p(log, 10 + i); CHECK(q.retire(3, p, std::nullopt, nullptr) == RetireStatus::Accepted); }
    CHECK(q.collect(3, nullptr).released == 4);
    CHECK((*log == std::vector<int>{10, 11, 12, 13}));
}

void refuses_values_never_signalled() {
    auto log = std::make_shared<std::vector<int>>();
    FenceRetirementQueue<Probe> q;
    Probe p(log, 1);
    CHECK(q.retire(1, p, std::nullopt, nullptr) == RetireStatus::NotSignalled);
    CHECK(p.log != nullptr); // handed back untouched
    CHECK(q.note_signalled(4) == SignalStatus::Accepted);
    CHECK(q.retire(0, p, std::nullopt, nullptr) == RetireStatus::NotSignalled);
    CHECK(q.retire(5, p, std::nullopt, nullptr) == RetireStatus::NotSignalled);
    CHECK(p.log != nullptr && q.pending() == 0);
    CHECK(q.note_signalled(4) == SignalStatus::NotIncreasing);
    CHECK(q.note_signalled(3) == SignalStatus::NotIncreasing);
    CHECK(q.note_signalled(0) == SignalStatus::NotIncreasing);
    CHECK(q.note_signalled(kMax) == SignalStatus::NotIncreasing);
    CHECK(q.last_signalled() == 4);
    CHECK(q.retire(4, p, std::nullopt, nullptr) == RetireStatus::Accepted);
    CHECK(q.collect(4, nullptr).released == 1 && log->size() == 1);
}

void refuses_impossible_completed_values() {
    auto log = std::make_shared<std::vector<int>>();
    FenceRetirementQueue<Probe> q;
    CHECK(q.note_signalled(2) == SignalStatus::Accepted);
    Probe p(log, 1); CHECK(q.retire(2, p, std::nullopt, nullptr) == RetireStatus::Accepted);
    auto r = q.collect(3, nullptr);
    CHECK(r.status == CollectStatus::CompletedAheadOfSignal && r.released == 0 && log->empty());
    CHECK(q.collect(1, nullptr).status == CollectStatus::Ok);
    r = q.collect(0, nullptr);
    CHECK(r.status == CollectStatus::CompletedWentBackwards && r.released == 0);
    CHECK(q.last_completed() == 1 && q.pending() == 1);
    CHECK(q.collect(2, nullptr).released == 1);
}

void device_removal_releases_nothing_until_torn_down() {
    auto log = std::make_shared<std::vector<int>>();
    mem::MtbUmaMemoryManager uma; init(uma);
    const auto t = track(uma, 7, 64);
    FenceRetirementQueue<Probe> q;
    CHECK(q.note_signalled(1) == SignalStatus::Accepted);
    Probe p(log, 1); CHECK(q.retire(1, p, t, &uma) == RetireStatus::Accepted);
    auto r = q.collect(kMax, &uma);
    CHECK(r.status == CollectStatus::DeviceLost && r.released == 0 && log->empty());
    CHECK(q.device_lost());
    CHECK(q.note_signalled(2) == SignalStatus::DeviceLost);
    Probe p2(log, 2); CHECK(q.retire(1, p2, std::nullopt, nullptr) == RetireStatus::DeviceLost);
    CHECK(q.collect(1, &uma).status == CollectStatus::DeviceLost);
    // Not torn down yet: refused.
    CHECK(!q.release_all_after_idle(kMax, &uma, false));
    CHECK(log->empty() && uma.telemetry().gpu_allocated_bytes == 64);
    const auto all = q.release_all_after_idle(kMax, &uma, true);
    CHECK(all && all->released == 1 && all->uma_release_failures == 0);
    CHECK(uma.allocations().empty());
}

void release_all_requires_idle() {
    auto log = std::make_shared<std::vector<int>>();
    FenceRetirementQueue<Probe> q;
    CHECK(q.note_signalled(3) == SignalStatus::Accepted);
    Probe a(log, 1), b(log, 2);
    CHECK(q.retire(1, a, std::nullopt, nullptr) == RetireStatus::Accepted);
    CHECK(q.retire(3, b, std::nullopt, nullptr) == RetireStatus::Accepted);
    CHECK(!q.release_all_after_idle(2, nullptr));
    CHECK(!q.release_all_after_idle(2, nullptr, true)); // torn-down means nothing without removal
    CHECK(q.pending() == 2 && log->empty());
    const auto all = q.release_all_after_idle(3, nullptr);
    CHECK(all && all->released == 2 && (*log == std::vector<int>{1, 2}));
    CHECK(q.last_completed() == 3);
}

void uma_ticket_rules() {
    auto log = std::make_shared<std::vector<int>>();
    mem::MtbUmaMemoryManager uma; init(uma);
    const auto t = track(uma, 9, 32);
    FenceRetirementQueue<Probe> q;
    CHECK(q.note_signalled(1) == SignalStatus::Accepted);
    Probe p(log, 1);
    CHECK(q.retire(1, p, UmaTicket{9, t.serial + 1}, &uma) == RetireStatus::UnknownUmaTicket);
    CHECK(q.retire(1, p, UmaTicket{10, t.serial}, &uma) == RetireStatus::UnknownUmaTicket);
    CHECK(q.retire(1, p, t, nullptr) == RetireStatus::UnknownUmaTicket);
    CHECK(q.retire(1, p, t, &uma) == RetireStatus::Accepted);
    Probe p2(log, 2);
    CHECK(q.retire(1, p2, t, &uma) == RetireStatus::DuplicateUmaTicket);
    CHECK(p2.log != nullptr);
    // The owner released the record some other way: payload still goes, failure counted.
    CHECK(static_cast<bool>(uma.release_allocation(9, t.serial)));
    const auto r = q.collect(1, &uma);
    CHECK(r.released == 1 && r.uma_release_failures == 1 && log->size() == 1);
}

void destroyed_with_pending_work_leaks_instead_of_releasing() {
    auto log = std::make_shared<std::vector<int>>();
    const auto before = FenceRetirementQueue<Probe>::leaked_on_destroy_count();
    {
        FenceRetirementQueue<Probe> q;
        CHECK(q.note_signalled(1) == SignalStatus::Accepted);
        Probe p(log, 1); CHECK(q.retire(1, p, std::nullopt, nullptr) == RetireStatus::Accepted);
    }
    CHECK(log->empty());
    CHECK(FenceRetirementQueue<Probe>::leaked_on_destroy_count() == before + 1);
}

} // namespace

int main() {
    {
        using namespace mtb::graphics;
        CHECK(preview_side(1919, .5f) == 960);
        CHECK(preview_side(1, .25f) == 1);
        CHECK(!preview_side(1, std::numeric_limits<float>::quiet_NaN()));
        CHECK(!preview_side(16385, .5f) && !preview_side(64, 1.1f));
        PreviewTargetBudget<std::unique_ptr<int>> budget;
        mem::UmaPlatformSnapshot snap;
        snap.os_available_known = true;
        CHECK(!budget.reserve(snap, 100));
        snap.live_gpu_budget_bytes = 100;
        CHECK(!budget.reserve(snap, 101));
        CHECK(budget.reserve(snap, 100));
        std::unique_ptr<int> old;
        CHECK(budget.commit(old, 0, 0));
        old = std::make_unique<int>(1);
        CHECK(budget.reserve(snap, 90) && budget.live_bytes() == 190);
        CHECK(!budget.commit(old, 4, 3) && old && budget.live_bytes() == 190);
        CHECK(!budget.commit(old, 4, kMax) && old);
        budget.cancel();
        CHECK(budget.live_bytes() == 100);
        std::optional<UmaTicket> temporal, rays;
        CHECK(budget.reserve_group(snap, 64, "history", temporal));
        CHECK(!budget.reserve_group(snap, 12, "duplicate", temporal));
        snap.live_gpu_budget_bytes = 36;
        CHECK(!budget.reserve_group(snap, 37, "rays", rays));
        CHECK(budget.reserve_group(snap, 36, "rays", rays));
        CHECK(budget.live_bytes() == 200);
        CHECK(!budget.release_group(temporal, 4, 3));
        CHECK(!budget.release_group(rays, 4, kMax));
        auto stale = rays;
        CHECK(budget.release_group(rays, 4, 4));
        CHECK(!budget.release_group(stale, 4, 4));
        CHECK(budget.release_group(temporal, 4, 4) && budget.live_bytes() == 100);
        snap.live_gpu_budget_bytes = 100;
        CHECK(budget.reserve(snap, 80));
        CHECK(budget.commit(old, 5, 5) && !old && budget.live_bytes() == 80);
        old=std::make_unique<int>(2);
        CHECK(budget.reserve(snap, 40));
        CHECK(!budget.commit(old, 0, 0) && old && budget.live_bytes()==80);
        CHECK(budget.reserve(snap, 40));
        CHECK(budget.commit(old, 1, 1) && !old && budget.live_bytes()==40);
        budget.reset_after_fence();
        CHECK(budget.live_bytes() == 0);
    }
    releases_only_completed_values_in_fence_order();
    same_fence_keeps_submission_order();
    refuses_values_never_signalled();
    refuses_impossible_completed_values();
    device_removal_releases_nothing_until_torn_down();
    release_all_requires_idle();
    uma_ticket_rules();
    destroyed_with_pending_work_leaks_instead_of_releasing();
    std::printf("gpu_fence_retirement_test: %d/%d checks passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
