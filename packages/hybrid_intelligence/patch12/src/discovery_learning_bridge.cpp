#include "mtbx/hi/discovery_learning_bridge.hpp"
#include <utility>
namespace mtbx::hi::patch12 {
namespace {
ExperimentOutcome map_outcome(patch11::Outcome outcome) noexcept {
    switch (outcome) {
    case patch11::Outcome::EligibleForApproval: return ExperimentOutcome::Improved;
    case patch11::Outcome::RejectNoImprovement: return ExperimentOutcome::NoImprovement;
    case patch11::Outcome::RejectRegression: return ExperimentOutcome::Regression;
    case patch11::Outcome::RejectStability: return ExperimentOutcome::Unstable;
    case patch11::Outcome::RejectMemory: return ExperimentOutcome::MemoryExceeded;
    case patch11::Outcome::RejectLicense: return ExperimentOutcome::RejectedLicense;
    case patch11::Outcome::RejectProvenance: return ExperimentOutcome::RejectedProvenance;
    case patch11::Outcome::RejectIdentity:
    case patch11::Outcome::RejectWorkload:
    case patch11::Outcome::RejectIncompleteLesson:
    case patch11::Outcome::RejectInvalidScore:
        return ExperimentOutcome::FailedRuntime;
    }
    return ExperimentOutcome::FailedRuntime;
}
}
RepositoryStatus append_discovery_evaluation(
    LearningRepository& repository,
    const patch11::Candidate& candidate,
    const patch11::Evaluation& evaluation,
    const std::string& event_id,
    std::uint64_t recorded_at_unix_ns) {
    KnowledgeRecord record{};
    record.event_id = event_id;
    record.algorithm_id = candidate.algorithm_id;
    record.algorithm_version = candidate.version;
    record.workload_id = candidate.workload_id;
    record.source_ref = candidate.source_uri;
    record.evidence_digest = candidate.evidence_digest;
    record.license_id = candidate.license_id;
    record.lesson = candidate.lesson;
    record.failure_reason = evaluation.reason;
    record.outcome = map_outcome(evaluation.outcome);
    record.baseline_score = candidate.baseline_score;
    record.candidate_score = candidate.candidate_score;
    record.stability_score = candidate.stability;
    record.memory_bytes = candidate.estimated_memory_bytes;
    record.recorded_at_unix_ns = recorded_at_unix_ns;
    return repository.append(record);
}
} // namespace mtbx::hi::patch12
