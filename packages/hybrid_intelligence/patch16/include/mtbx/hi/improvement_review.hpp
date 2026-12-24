#pragma once
#include "mtbx/hi/algorithm_discovery.hpp"
#include "mtbx/hi/evidence_retrieval.hpp"
#include <array>
#include <cstddef>
#include <string>
#include <vector>
namespace mtbx::hi::patch16 {
struct Review {
    patch11::Evaluation evaluation{};
    patch15::RetrievalStatus history_status{patch15::RetrievalStatus::Ok};
    std::vector<patch12::KnowledgeRecord> prior_records;
    std::array<std::size_t, 10u> prior_outcome_counts{};
    std::size_t prior_total_matches{0u};
    bool history_truncated{false};
    bool historical_regression_warning{false};
    bool human_review_allowed{false};
    std::string explanation;
};
// Combines the existing safety gate with workload+algorithm-scoped historical evidence.
// Historical failures are surfaced to reviewers; they are not silently treated as proof
// that a new version must fail. This function never activates or retires an algorithm.
[[nodiscard]] Review review_candidate(
    const patch12::LearningRepository& repository,
    const patch11::Candidate& candidate,
    const patch11::Policy& policy,
    std::size_t history_limit = 100u);
} // namespace mtbx::hi::patch16
