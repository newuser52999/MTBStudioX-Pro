#include "../../Source/Core/intelligence/experiment_knowledge_index.hpp"

#if defined(_WIN32)
#include <iostream>
#include <string>
#include <vector>

using namespace mtb::ai::v2::learning;

static ExperimentFinding make_finding(const std::string& id,
                                      const std::string& task,
                                      Studio studio) {
    ExperimentFinding f;
    f.record_id = id;
    f.experiment_id = "exp-" + id;
    f.studio = studio;
    f.task_class = task;
    f.algorithm_id = "algorithm-" + task;
    f.algorithm_version = "v1";
    f.baseline_revision = "base";
    f.candidate_revision = "candidate";
    f.source_uri = "https://example.invalid/" + id;
    f.source_license_spdx = "MIT";
    f.repository_commit = "commit-" + id;
    f.outcome = ExperimentOutcome::Passed;
    f.tests_passed = 5;
    f.benchmark_samples = 10;
    f.baseline_median_ns = 1000.0;
    f.candidate_median_ns = 900.0;
    f.correctness_parity_verified = true;
    f.stdout_sha256 =
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    f.stderr_sha256 =
        "cb8379ac2098aa165029e3938a51da0bcecfc008fd6795f401178647f96c5b34";
    return f;
}

int main() {
    std::vector<ExperimentFinding> records;
    records.push_back(make_finding("g1", "pathfinding", Studio::Game));
    records.push_back(make_finding("a1", "animation", Studio::Animation));
    records.push_back(make_finding("s1", "pathfinding", Studio::Shared));
    records.push_back(make_finding("m1", "rendering", Studio::Movie));
    records.push_back(make_finding("sim1", "pathfinding", Studio::Simulation));
    records.push_back(records.front()); // Duplicate ID is rejected by index build.

    ExperimentFinding invalid = make_finding("bad", "pathfinding", Studio::Game);
    invalid.source_license_spdx.clear();
    records.push_back(invalid);

    ExperimentKnowledgeIndex index(100);
    const auto built = index.rebuild(records);
    if (!built.success || !index.ready() || index.size() != 5 ||
        built.duplicate_ids != 1 || built.rejected_invalid != 1) return 1;

    KnowledgeQuery query;
    query.requesting_studio = Studio::Game;
    query.task_class = "pathfinding";
    query.algorithm_id = "algorithm-pathfinding";
    query.max_results = 10;

    const auto indexed = index.retrieve(query);
    const auto linear = retrieve_experiment_knowledge(
        std::vector<ExperimentFinding>(records.begin(), records.begin() + 5), query);
    if (!indexed.index_ready || indexed.candidate_records_examined != 3 ||
        indexed.total_indexed_records != 5 ||
        indexed.retrieval.findings.size() != linear.findings.size()) return 2;
    for (std::size_t i = 0; i < linear.findings.size(); ++i) {
        const auto& a = indexed.retrieval.findings[i];
        const auto& b = linear.findings[i];
        if (a.source_index != b.source_index ||
            a.relevance_score != b.relevance_score ||
            a.high_confidence != b.high_confidence) return 3;
    }

    query.allow_cross_studio = false;
    const auto local = index.retrieve(query);
    for (const auto& item : local.retrieval.findings) {
        const auto studio = item.source_index < 5
            ? records[item.source_index].studio : Studio::Shared;
        if (studio != Studio::Game && studio != Studio::Shared) return 4;
    }

    ExperimentKnowledgeIndex too_small(2);
    const auto rejected = too_small.rebuild(records);
    if (rejected.success || too_small.ready() ||
        rejected.ledger_error != ERROR_FILE_TOO_LARGE) return 5;

    wchar_t temp_dir[MAX_PATH]{};
    wchar_t temp_file[MAX_PATH]{};
    if (GetTempPathW(MAX_PATH, temp_dir) == 0 ||
        GetTempFileNameW(temp_dir, L"mtb", 0, temp_file) == 0) return 6;
    DeleteFileW(temp_file);
    AppendOnlyExperimentLedger writer(temp_file);
    for (std::size_t i = 0; i < 5; ++i) {
        if (!writer.append(records[i]).success) { DeleteFileW(temp_file); return 7; }
    }
    ExperimentKnowledgeIndex from_disk;
    const auto disk_build = from_disk.rebuild_from_ledger(temp_file);
    if (!disk_build.success || from_disk.size() != 5 ||
        from_disk.retrieve(query).retrieval.findings.empty()) { DeleteFileW(temp_file); return 8; }

    // The cap must be enforced by the reader, not after loading the full ledger.
    if (!too_small.rebuild(std::vector<ExperimentFinding>{records.front()}).success) {
        DeleteFileW(temp_file); return 10;
    }
    const auto disk_rejected = too_small.rebuild_from_ledger(temp_file);
    if (disk_rejected.success || disk_rejected.ledger_error != ERROR_FILE_TOO_LARGE ||
        disk_rejected.detail != "ledger exceeds configured record count limit" ||
        too_small.ready() || too_small.size() != 0 ||
        too_small.retrieve(query).index_ready) { DeleteFileW(temp_file); return 11; }
    ExperimentKnowledgeIndex exact(5);
    const auto exact_build = exact.rebuild_from_ledger(temp_file);
    if (!exact_build.success || !exact.ready() || exact.size() != 5) {
        DeleteFileW(temp_file); return 12;
    }
    const auto disk_ranked = exact.retrieve(query);
    if (disk_ranked.retrieval.findings.size() != local.retrieval.findings.size()) {
        DeleteFileW(temp_file); return 13;
    }
    for (std::size_t i = 0; i < local.retrieval.findings.size(); ++i) {
        const auto& a = disk_ranked.retrieval.findings[i];
        const auto& b = local.retrieval.findings[i];
        if (a.source_index != b.source_index || a.relevance_score != b.relevance_score ||
            a.high_confidence != b.high_confidence || a.rationale != b.rationale) {
            DeleteFileW(temp_file); return 14;
        }
    }
    // A large decoded lesson cannot bypass a small record-count limit.
    std::size_t remaining = (std::numeric_limits<std::size_t>::max)();
    const auto initial = remaining;
    for (std::size_t i = 0; i < 5; ++i) {
        if (!charge_finding_payload(records[i], remaining)) return 22;
    }
    const auto exact_bytes = initial - remaining;
    ExperimentKnowledgeIndex exact_payload(5, exact_bytes);
    if (!exact_payload.rebuild_from_ledger(temp_file).success ||
        exact_payload.size() != 5) return 23;
    ExperimentKnowledgeIndex short_payload(5, exact_bytes - 1);
    if (!short_payload.rebuild({records.front()}).success) return 24;
    const auto short_disk = short_payload.rebuild_from_ledger(temp_file);
    if (short_disk.success || short_disk.ledger_error != ERROR_FILE_TOO_LARGE ||
        short_disk.detail != "ledger exceeds configured decoded payload limit" ||
        short_payload.ready() || short_payload.size() != 0) return 25;
    auto big = records.front();
    big.evidence_based_lesson.assign(16384, 'x');
    const auto short_direct = short_payload.rebuild({big});
    if (short_direct.success || short_direct.ledger_error != ERROR_FILE_TOO_LARGE ||
        short_payload.ready() || short_payload.size() != 0) return 26;
    ExperimentKnowledgeIndex empty_payload(5, 0);
    if (!empty_payload.rebuild({}).success || empty_payload.size() != 0 ||
        empty_payload.rebuild({records.front()}).success || empty_payload.ready()) return 27;
    std::size_t zero_remaining = 0;
    if (charge_finding_payload(big, zero_remaining) || zero_remaining != 0) return 28;

    ExperimentKnowledgeIndex zero(0);
    const auto zero_build = zero.rebuild_from_ledger(temp_file);
    DeleteFileW(temp_file);
    if (zero_build.success || zero_build.ledger_error != ERROR_FILE_TOO_LARGE ||
        zero.ready() || zero.size() != 0) return 15;
    if (!too_small.rebuild(std::vector<ExperimentFinding>{records.front()}).success ||
        !too_small.ready() || too_small.size() != 1) return 16;

    // Compare bounded queries to the complete ranking across all studios,
    // including tied scores, failure lessons and excluded evidence.
    std::vector<ExperimentFinding> mixed;
    for (std::size_t i = 0; i < 128; ++i) {
        auto f = make_finding("mixed-" + std::to_string(i), "pathfinding",
            static_cast<Studio>(i % 6));
        if (i % 7 == 0) {
            f.outcome = ExperimentOutcome::Failed;
            f.failure_reason = "fixture failure";
        } else if (i % 7 == 1) {
            f.stdout_truncated = true;
        } else if (i % 7 == 2) {
            f.outcome = ExperimentOutcome::Inconclusive;
        }
        if (i % 3 == 0) f.algorithm_id = "alternative";
        mixed.push_back(std::move(f));
    }
    ExperimentKnowledgeIndex mixed_index(128);
    if (!mixed_index.rebuild(mixed).success) return 17;
    for (unsigned studio = 0; studio < 6; ++studio) {
        for (bool cross : {false, true}) {
            for (bool failures : {false, true}) {
                query.requesting_studio = static_cast<Studio>(studio);
                query.allow_cross_studio = cross;
                query.include_failed_lessons = failures;
                query.max_results = mixed.size();
                const auto full = mixed_index.retrieve(query);
                for (std::size_t k : {0u, 1u, 3u, 20u, 128u, 256u}) {
                    query.max_results = k;
                    const auto bounded = mixed_index.retrieve(query);
                    const auto direct = retrieve_experiment_knowledge(mixed, query);
                    const auto expected = (std::min)(k, full.retrieval.findings.size());
                    if (bounded.retrieval.findings.size() != expected ||
                        direct.findings.size() != expected) return 18;
                    for (std::size_t j = 0; j < expected; ++j) {
                        const auto& a = full.retrieval.findings[j];
                        for (const auto* b : {&bounded.retrieval.findings[j], &direct.findings[j]}) {
                            if (a.source_index != b->source_index ||
                                a.relevance_score != b->relevance_score ||
                                a.high_confidence != b->high_confidence ||
                                a.rationale != b->rationale) return 19;
                        }
                    }
                    if (k != 0 && (bounded.candidate_records_examined != full.candidate_records_examined ||
                        bounded.retrieval.rejected_inconclusive != full.retrieval.rejected_inconclusive ||
                        bounded.retrieval.rejected_truncated != full.retrieval.rejected_truncated)) return 20;
                    if (k == 1 && (bounded.retrieval.findings.capacity() > 8 ||
                        direct.findings.capacity() > 8)) return 21;
                }
            }
        }
    }

    // A cleared or failed rebuild must not expose any previous task bucket.
    mixed_index.clear();
    query.task_class = "pathfinding";
    query.max_results = 1;
    if (mixed_index.ready() || mixed_index.size() != 0 ||
        mixed_index.retrieve(query).index_ready) return 29;
    if (!mixed_index.rebuild({records[1]}).success || !mixed_index.ready() ||
        mixed_index.size() != 1 ||
        mixed_index.retrieve(query).candidate_records_examined != 0) return 30;
    query.task_class = "animation";
    query.requesting_studio = Studio::Animation;
    query.algorithm_id = "algorithm-animation";
    if (mixed_index.retrieve(query).retrieval.findings.size() != 1) return 31;
    if (mixed_index.rebuild(std::vector<ExperimentFinding>(129, records[1])).success ||
        mixed_index.ready() || mixed_index.size() != 0 ||
        mixed_index.retrieve(query).index_ready) return 32;
    if (!mixed_index.rebuild({}).success || !mixed_index.ready() ||
        mixed_index.size() != 0 ||
        mixed_index.retrieve(query).candidate_records_examined != 0) return 33;

    index.clear();
    if (index.ready() || index.size() != 0) return 9;

    std::cout << "Rebuildable knowledge index tests passed.\n";
    return 0;
}
#else
int main() { return 0; }
#endif
