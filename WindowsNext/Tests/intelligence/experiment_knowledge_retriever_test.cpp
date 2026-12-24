#include "../../Source/Core/intelligence/experiment_knowledge_retriever.hpp"

#if defined(_WIN32)
#include <iostream>
#include <vector>

using namespace mtb::ai::v2::learning;

static ExperimentFinding make_finding(const char* id, Studio studio,
                                      ExperimentOutcome outcome) {
    ExperimentFinding f;
    f.record_id = id;
    f.experiment_id = std::string("exp-") + id;
    f.studio = studio;
    f.task_class = "pathfinding";
    f.algorithm_id = "astar";
    f.algorithm_version = "v2";
    f.baseline_revision = "base";
    f.candidate_revision = "candidate";
    f.source_uri = "https://example.invalid/source";
    f.source_license_spdx = "MIT";
    f.repository_commit = "abc123";
    f.outcome = outcome;
    f.tests_passed = outcome == ExperimentOutcome::Passed ? 8u : 0u;
    f.tests_failed = 0;
    f.correctness_parity_verified = outcome == ExperimentOutcome::Passed;
    f.benchmark_samples = outcome == ExperimentOutcome::Passed ? 10u : 0u;
    f.stdout_sha256 =
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    f.stderr_sha256 =
        "cb8379ac2098aa165029e3938a51da0bcecfc008fd6795f401178647f96c5b34";
    if (outcome == ExperimentOutcome::Failed)
        f.failure_reason = "candidate exceeded node budget";
    return f;
}

int main() {
    std::vector<ExperimentFinding> records;
    records.push_back(make_finding("game", Studio::Game, ExperimentOutcome::Passed));
    records.push_back(make_finding("shared", Studio::Shared, ExperimentOutcome::Passed));
    records.push_back(make_finding("animation", Studio::Animation, ExperimentOutcome::Passed));
    records.push_back(make_finding("failed", Studio::Simulation, ExperimentOutcome::Failed));
    records.push_back(make_finding("inconclusive", Studio::Movie, ExperimentOutcome::Inconclusive));

    auto truncated = make_finding("truncated", Studio::Game, ExperimentOutcome::Passed);
    truncated.stdout_truncated = true;
    records.push_back(truncated);

    auto invalid = make_finding("invalid", Studio::Game, ExperimentOutcome::Passed);
    invalid.stdout_sha256 = "bad";
    records.push_back(invalid);

    KnowledgeQuery query;
    query.requesting_studio = Studio::Game;
    query.task_class = "pathfinding";
    query.algorithm_id = "astar";
    query.max_results = 10;
    const auto result = retrieve_experiment_knowledge(records, query);
    if (result.findings.size() != 4) return 1;
    if (result.findings[0].source_index != 0 ||
        result.findings[0].relevance_score <= result.findings[1].relevance_score)
        return 2;
    if (!result.findings[0].high_confidence) return 3;
    if (result.rejected_invalid != 1 || result.rejected_inconclusive != 1 ||
        result.rejected_truncated != 1) return 4;

    query.allow_cross_studio = false;
    const auto local_only = retrieve_experiment_knowledge(records, query);
    for (const auto& item : local_only.findings) {
        const auto studio = records[item.source_index].studio;
        if (studio != Studio::Game && studio != Studio::Shared) return 5;
    }

    query.allow_cross_studio = true;
    query.include_failed_lessons = false;
    const auto no_failures = retrieve_experiment_knowledge(records, query);
    for (const auto& item : no_failures.findings) {
        if (records[item.source_index].outcome != ExperimentOutcome::Passed)
            return 6;
    }

    query.task_class.clear();
    if (!retrieve_experiment_knowledge(records, query).findings.empty()) return 7;

    wchar_t temp_dir[MAX_PATH]{};
    wchar_t temp_file[MAX_PATH]{};
    if (GetTempPathW(MAX_PATH, temp_dir) == 0 ||
        GetTempFileNameW(temp_dir, L"mtb", 0, temp_file) == 0) return 8;
    DeleteFileW(temp_file);
    AppendOnlyExperimentLedger writer(temp_file);
    for (std::size_t i = 0; i + 1 < records.size(); ++i) {
        if (!writer.append(records[i]).success) { DeleteFileW(temp_file); return 9; }
    }
    query.task_class = "pathfinding";
    query.include_failed_lessons = true;
    const auto from_disk = retrieve_experiment_knowledge_from_ledger(temp_file, query);
    DeleteFileW(temp_file);
    if (!from_disk.ledger_loaded || from_disk.ledger_error != ERROR_SUCCESS ||
        from_disk.findings.size() != 4) return 10;

    std::cout << "Cross-studio experiment knowledge retrieval tests passed.\n";
    return 0;
}
#else
int main() { return 0; }
#endif
