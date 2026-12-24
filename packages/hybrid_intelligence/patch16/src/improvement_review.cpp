#include "mtbx/hi/improvement_review.hpp"
#include <algorithm>
namespace mtbx::hi::patch16 {
Review review_candidate(
    const patch12::LearningRepository& repository,
    const patch11::Candidate& candidate,
    const patch11::Policy& policy,
    std::size_t history_limit) {
    Review review{};
    review.evaluation = patch11::evaluate_candidate(candidate, policy);
    if (history_limit == 0u || history_limit > 1000u) {
        review.history_status = patch15::RetrievalStatus::InvalidQuery;
        review.explanation = "history limit must be between 1 and 1000; human review is blocked";
        return review;
    }
    patch15::Query query{};
    query.workload_id = candidate.workload_id;
    query.algorithm_id = candidate.algorithm_id;
    query.max_results = history_limit;
    const auto history = patch15::retrieve(repository, query);
    review.history_status = history.status;
    review.prior_records = history.records;
    review.prior_outcome_counts = history.outcome_counts;
    review.prior_total_matches = history.total_matches;
    review.history_truncated = history.truncated;
    review.historical_regression_warning =
        history.outcome_counts[static_cast<std::size_t>(patch12::ExperimentOutcome::Regression)] > 0u ||
        history.outcome_counts[static_cast<std::size_t>(patch12::ExperimentOutcome::Unstable)] > 0u ||
        history.outcome_counts[static_cast<std::size_t>(patch12::ExperimentOutcome::FailedBuild)] > 0u ||
        history.outcome_counts[static_cast<std::size_t>(patch12::ExperimentOutcome::FailedRuntime)] > 0u;
    const bool history_readable =
        history.status == patch15::RetrievalStatus::Ok;
    review.human_review_allowed = review.evaluation.may_request_human_approval && history_readable;
    if (!review.evaluation.may_request_human_approval) {
        review.explanation = "candidate failed the existing discovery safety gate: " + review.evaluation.reason;
    } else if (!history_readable) {
        review.explanation = "candidate passed discovery checks, but historical evidence could not be read; approval review is blocked";
    } else if (review.historical_regression_warning) {
        review.explanation = "candidate passed discovery checks; prior failures for this algorithm/workload are surfaced for human review";
    } else {
        review.explanation = "candidate passed discovery checks and workload-scoped history retrieval; human review only";
    }
    if (review.history_truncated) review.explanation += "; history is truncated and older records were omitted";
    return review;
}
} // namespace mtbx::hi::patch16
