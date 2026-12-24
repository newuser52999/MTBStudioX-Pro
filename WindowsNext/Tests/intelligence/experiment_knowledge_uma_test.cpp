#include "../../Source/Core/intelligence/experiment_knowledge_uma.hpp"

#if defined(_WIN32)
#include <atomic>
#include <iostream>
#include <thread>
#include <type_traits>

using namespace mtb::ai::v2::learning;
using namespace mtb::memory;

static ExperimentFinding finding() {
    ExperimentFinding f;
    f.record_id = "uma-record";
    f.experiment_id = "uma-exp";
    f.studio = Studio::Game;
    f.task_class = "pathfinding";
    f.algorithm_id = "astar";
    f.algorithm_version = "v1";
    f.baseline_revision = "base";
    f.candidate_revision = "candidate";
    f.source_uri = "https://example.invalid/algorithm";
    f.source_license_spdx = "MIT";
    f.repository_commit = "commit";
    f.outcome = ExperimentOutcome::Passed;
    f.tests_passed = 5;
    f.benchmark_samples = 10;
    f.baseline_median_ns = 1000.0;
    f.candidate_median_ns = 900.0;
    f.correctness_parity_verified = true;
    f.stdout_sha256 = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    f.stderr_sha256 = "cb8379ac2098aa165029e3938a51da0bcecfc008fd6795f401678647f96c5b34";
    return f;
}

int main() {
    static_assert(!std::is_copy_constructible_v<UmaAdmittedExperimentKnowledgeIndex>);
    static_assert(!std::is_move_constructible_v<UmaAdmittedExperimentKnowledgeIndex>);
    constexpr std::uint64_t MiB = kBytesPerMiB;
    MtbUmaMemoryManager manager;
    UmaManagerConfig config;
    config.platform.physical_ram_bytes = 16 * MiB;
    config.platform.os_reserved_floor_bytes = 4 * MiB;
    config.platform.estimated_gpu_cap_bytes = 12 * MiB;
    if (!manager.initialize(config)) return 1;
    const KnowledgeUmaBudget policy{8, 64 * 1024, 4 * MiB, 2 * MiB};
    const std::vector<ExperimentFinding> records{finding()};
    KnowledgeQuery query;
    query.task_class = "pathfinding";
    query.requesting_studio = Studio::Game;
    query.max_results = 1;

    // Other subsystems use the exact same manager; no second ledger.
    const auto gpu = manager.reserve_allocation("render", UmaDomain::GpuRender,
        EvictionPriority::Normal, 9 * MiB);
    if (!gpu) return 2;
    {
        UmaAdmittedExperimentKnowledgeIndex index(manager, policy);
        const auto denied = index.rebuild_from_ledger(L"missing-ledger.jsonl");
        if (denied.success || denied.ledger_error != ERROR_NOT_ENOUGH_MEMORY ||
            denied.detail != "shared UMA admission refused knowledge index" ||
            index.ready() || index.has_reservation() ||
            manager.telemetry().total_allocated_bytes != 9 * MiB) return 3;
        if (!manager.release_allocation(gpu.value().id, gpu.value().serial)) return 4;
        if (!index.rebuild(records).success || !index.ready() || index.size() != 1 ||
            !index.has_reservation() || index.retrieve(query).retrieval.findings.size() != 1 ||
            manager.telemetry().cpu_allocated_bytes != 4 * MiB) return 5;
        const auto allocations = manager.allocations();
        if (allocations.size() != 1 || allocations.front().domain != UmaDomain::CpuHost ||
            allocations.front().priority != EvictionPriority::CriticalPinned ||
            manager.confirm_eviction(allocations.front().allocation_id, allocations.front().serial)) return 6;
        if (manager.reserve_allocation("npu", UmaDomain::NpuWeights,
                EvictionPriority::Normal, 9 * MiB)) return 7;
        if (!index.rebuild(records).success || manager.telemetry().active_allocations != 1 ||
            manager.allocations().front().serial == allocations.front().serial) return 8;
        if (index.rebuild(std::vector<ExperimentFinding>(9, records.front())).success ||
            index.ready() || index.size() != 0 || index.has_reservation() ||
            manager.telemetry().total_allocated_bytes != 0) return 9;
        if (!index.rebuild(records).success || !index.clear() || !index.clear() ||
            manager.telemetry().active_allocations != 0 || index.ready() ||
            index.retrieve(query).index_ready) return 10;
        if (!index.rebuild(records).success) return 11;
    }
    if (manager.telemetry().total_allocated_bytes != 0) return 12;
    {
        UmaAdmittedExperimentKnowledgeIndex invalid(manager, {8, 64 * 1024, 64 * 1024, MiB});
        if (invalid.rebuild(records).success || invalid.has_reservation() ||
            manager.telemetry().active_allocations != 0) return 13;
    }
    {
        UmaAdmittedExperimentKnowledgeIndex limited(manager, {8, 1, 4 * MiB, MiB});
        if (limited.rebuild(records).success || limited.has_reservation() ||
            limited.ready() || manager.telemetry().active_allocations != 0) return 14;
    }
    wchar_t temp_dir[MAX_PATH]{}, temp_file[MAX_PATH]{};
    if (GetTempPathW(MAX_PATH, temp_dir) == 0 ||
        GetTempFileNameW(temp_dir, L"uma", 0, temp_file) == 0) return 15;
    DeleteFileW(temp_file);
    AppendOnlyExperimentLedger writer(temp_file);
    if (!writer.append(records.front()).success) { DeleteFileW(temp_file); return 16; }
    {
        UmaAdmittedExperimentKnowledgeIndex disk(manager, policy);
        if (!disk.rebuild_from_ledger(temp_file).success || !disk.ready() ||
            disk.retrieve(query).retrieval.findings.size() != 1 ||
            manager.telemetry().cpu_allocated_bytes != 4 * MiB) { DeleteFileW(temp_file); return 17; }
        DeleteFileW(temp_file);
        if (disk.rebuild_from_ledger(temp_file).success || disk.has_reservation() ||
            disk.ready() || manager.telemetry().active_allocations != 0) return 18;
    }
    // Rebuild after uninitialized-manager refusal using the same index owner.
    MtbUmaMemoryManager uninitialized;
    UmaAdmittedExperimentKnowledgeIndex index(uninitialized, policy);
    if (index.rebuild(records).success || index.has_reservation()) return 19;
    if (!uninitialized.initialize(config) || !index.rebuild(records).success ||
        !index.clear() || uninitialized.telemetry().active_allocations != 0) return 20;
    // Four independent owners compete for three reservations in one pool.
    std::atomic<unsigned> attempted{0}, admitted{0};
    std::vector<std::thread> workers;
    for (unsigned i = 0; i < 4; ++i) {
        workers.emplace_back([&] {
            UmaAdmittedExperimentKnowledgeIndex worker(manager, policy);
            if (worker.rebuild(records).success) ++admitted;
            ++attempted;
            while (attempted.load() != 4) std::this_thread::yield();
        });
    }
    for (auto& worker : workers) worker.join();
    if (admitted.load() != 3 || manager.telemetry().active_allocations != 0 ||
        manager.telemetry().peak_allocated_bytes != 12 * MiB) return 21;

    // Simulate a contract violation: an external owner releases our ticket
    // and reuses the ID. The stale serial must never release the new owner.
    {
        UmaAdmittedExperimentKnowledgeIndex stale(manager, policy);
        if (!stale.rebuild(records).success) return 22;
        const auto old = manager.allocations().front();
        if (!manager.release_allocation(old.allocation_id, old.serial)) return 23;
        const auto other = manager.reserve_allocation("other-owner", UmaDomain::MediaCodec,
            EvictionPriority::Normal, MiB);
        if (!other || other.value().id != old.allocation_id ||
            other.value().serial == old.serial) return 24;
        if (stale.clear() || stale.ready() || stale.rebuild(records).success ||
            manager.telemetry().media_allocated_bytes != MiB ||
            manager.telemetry().active_allocations != 1) return 25;
    }
    const auto remaining = manager.allocations();
    if (remaining.size() != 1 || remaining.front().tag != "other-owner" ||
        !manager.release_allocation(remaining.front().allocation_id, remaining.front().serial) ||
        manager.telemetry().active_allocations != 0) return 26;
    std::cout << "Shared UMA knowledge admission: 26 checks passed.\n";
    return 0;
}
#else
int main() { return 0; }
#endif
