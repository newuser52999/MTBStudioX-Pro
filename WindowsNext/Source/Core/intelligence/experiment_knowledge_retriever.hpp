#pragma once
// Cross-studio retrieval over validated experiment findings (WindowsNext C++17).
// This layer ranks supplied records; it never promotes or replaces production code.
#if defined(_WIN32)
#include "experiment_results_ledger.hpp"
#include "experiment_ledger_reader.hpp"

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace mtb::ai::v2::learning {

struct KnowledgeQuery final {
    Studio requesting_studio = Studio::Shared;
    std::string task_class;
    std::string algorithm_id;
    bool include_failed_lessons = true;
    bool allow_cross_studio = true;
    std::size_t max_results = 20;
};

struct RankedFinding final {
    std::size_t source_index = 0;
    int relevance_score = 0;
    bool high_confidence = false;
    std::string rationale;
};

struct RetrievalResult final {
    std::vector<RankedFinding> findings;
    std::size_t rejected_invalid = 0;
    std::size_t rejected_inconclusive = 0;
    std::size_t rejected_truncated = 0;
    bool ledger_loaded = false;
    DWORD ledger_error = ERROR_SUCCESS;
    std::string ledger_detail;
};

inline bool is_retrievable_outcome(const ExperimentFinding& f,
                                   const KnowledgeQuery& q) noexcept {
    if (f.outcome == ExperimentOutcome::Passed) {
        return f.tests_passed > 0 && f.tests_failed == 0 &&
               f.correctness_parity_verified;
    }
    if (q.include_failed_lessons &&
        f.outcome == ExperimentOutcome::Failed)
        return !f.failure_reason.empty() || !f.evidence_based_lesson.empty();
    return false;
}

inline RetrievalResult retrieve_experiment_knowledge(
    const std::vector<ExperimentFinding>& records,
    const KnowledgeQuery& query) {
    RetrievalResult result;
    if (query.task_class.empty() || query.max_results == 0) return result;

    for (std::size_t i = 0; i < records.size(); ++i) {
        const auto& f = records[i];
        std::string validation_error;
        if (!validate_finding(f, validation_error)) {
            ++result.rejected_invalid;
            continue;
        }
        if (!is_retrievable_outcome(f, query)) {
            ++result.rejected_inconclusive;
            continue;
        }
        if ((f.stdout_truncated || f.stderr_truncated) &&
            f.outcome == ExperimentOutcome::Passed) {
            ++result.rejected_truncated;
            continue;
        }

        int score = 0;
        std::string rationale;
        if (f.task_class == query.task_class) {
            score += 100;
            rationale = "exact task-class match";
        } else {
            continue;
        }

        if (!query.algorithm_id.empty() &&
            f.algorithm_id == query.algorithm_id) {
            score += 50;
            rationale += "; exact algorithm match";
        }

        if (f.studio == query.requesting_studio) {
            score += 30;
            rationale += "; same studio";
        } else if (f.studio == Studio::Shared) {
            score += 20;
            rationale += "; shared cross-studio finding";
        } else if (query.allow_cross_studio) {
            score += 10;
            rationale += "; related finding from another studio";
        } else {
            continue;
        }

        const bool high_confidence =
            f.outcome == ExperimentOutcome::Passed &&
            f.correctness_parity_verified && f.tests_passed > 0 &&
            f.tests_failed == 0 && !f.stdout_truncated &&
            !f.stderr_truncated && f.benchmark_samples > 0 &&
            !f.stdout_sha256.empty() && !f.stderr_sha256.empty();

        if (f.outcome == ExperimentOutcome::Passed) {
            score += 25;
            rationale += "; tests passed with correctness parity";
            if (f.benchmark_samples > 0) {
                score += 10;
                rationale += "; benchmark measurements available";
            }
            if (!f.stdout_sha256.empty() && !f.stderr_sha256.empty()) {
                score += 5;
                rationale += "; both output digests available";
            }
        } else {
            score += 8;
            rationale += "; failure lesson retained, not treated as a successful implementation";
        }

        result.findings.push_back(
            RankedFinding{i, score, high_confidence, std::move(rationale)});
    }

    std::stable_sort(result.findings.begin(), result.findings.end(),
        [](const RankedFinding& a, const RankedFinding& b) {
            if (a.relevance_score != b.relevance_score)
                return a.relevance_score > b.relevance_score;
            return a.source_index < b.source_index;
        });
    if (result.findings.size() > query.max_results)
        result.findings.resize(query.max_results);
    return result;
}

} // namespace mtb::ai::v2::learning
#endif // _WIN32
