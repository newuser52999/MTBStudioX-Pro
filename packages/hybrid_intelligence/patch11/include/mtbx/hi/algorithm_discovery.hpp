#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::hi::patch11 {
enum class Stage : std::uint8_t { Discovered=0, Screened, Benchmarked, RegressionPassed, Validated, AwaitingApproval, Approved, Rejected };
enum class Outcome : std::uint8_t { EligibleForApproval=0, RejectIdentity, RejectWorkload, RejectProvenance, RejectLicense, RejectRegression, RejectStability, RejectMemory, RejectNoImprovement, RejectIncompleteLesson, RejectInvalidScore };
struct Candidate {
 std::string algorithm_id, version, workload_id, source_uri, evidence_digest, license_id, lesson;
 double baseline_score{0.0}, candidate_score{0.0}, stability{0.0};
 std::uint64_t estimated_memory_bytes{0};
 bool source_verified{false}, evidence_verified{false}, license_commercially_approved{false};
 bool regression_passed{false}, sandbox_isolated{false};
};
struct Policy { std::string workload_id; double minimum_improvement{0.01}; double minimum_stability{0.95}; std::uint64_t memory_budget_bytes{0}; };
struct Evaluation { Outcome outcome{Outcome::RejectIdentity}; Stage next_stage{Stage::Rejected}; double improvement{0.0}; bool may_request_human_approval{false}; std::string reason; };
struct LearningRecord { std::string algorithm_id, version, workload_id, evidence_digest, lesson, reason; Outcome outcome{Outcome::RejectIdentity}; double baseline_score{0.0}, candidate_score{0.0}; };
[[nodiscard]] Evaluation evaluate_candidate(const Candidate&, const Policy&) noexcept;
[[nodiscard]] LearningRecord make_learning_record(const Candidate&, const Evaluation&);
} // namespace mtbx::hi::patch11
