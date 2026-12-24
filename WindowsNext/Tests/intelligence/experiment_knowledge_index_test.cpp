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
    DeleteFileW(temp_file);
    if (!disk_build.success || from_disk.size() != 5 ||
        from_disk.retrieve(query).retrieval.findings.empty()) return 8;

    index.clear();
    if (index.ready() || index.size() != 0) return 9;

    std::cout << "Rebuildable knowledge index tests passed.\n";
    return 0;
}
#else
int main() { return 0; }
#endif
