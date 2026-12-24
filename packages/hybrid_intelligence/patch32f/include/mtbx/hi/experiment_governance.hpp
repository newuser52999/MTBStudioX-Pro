#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::hi::experiment {
enum class State : std::uint8_t { Draft, Approved, Running, Completed, Failed, Cancelled };
enum class Decision : std::uint8_t { Inconclusive, KeepBaseline, CandidatePromising, RejectCandidate };
struct ResourceBudget {
 std::uint64_t max_wall_time_ms{300000u};
 std::uint64_t max_memory_bytes{512u*1024u*1024u};
 std::uint32_t max_cpu_threads{2u};
 std::uint32_t max_repetitions{10u};
 bool network_allowed{false};
};
struct ExperimentPlan {
 std::string experiment_id;
 std::string baseline_id;
 std::string candidate_id;
 std::string workload_id;
 std::string metric_id;
 std::string metric_unit;
 std::string baseline_source_ref;
 std::string candidate_source_ref;
 std::string expected_correctness_test_ref;
 ResourceBudget budget{};
 bool user_approved{false};
};
struct SandboxAttestation {
 bool isolated_workspace{false};
 bool network_disabled{false};
 bool resource_limits_enforced{false};
 bool protected_paths_excluded{false};
 std::string executor_id;
 std::string run_id;
};
struct BenchmarkEvidence {
 std::string algorithm_id;
 std::string workload_id;
 std::string metric_id;
 std::string metric_unit;
 std::string hardware_id;
 std::string compiler_id;
 std::string build_id;
 std::string evidence_ref;
 double value{0.0};
 std::uint64_t samples{0};
 bool lower_is_better{true};
 bool correctness_passed{false};
 bool licence_approved{false};
 bool isolated_run{false};
};
struct Evaluation {
 Decision decision{Decision::Inconclusive};
 double baseline_mean{0.0};
 double candidate_mean{0.0};
 double relative_change{0.0};
 std::uint64_t baseline_samples{0};
 std::uint64_t candidate_samples{0};
 std::string explanation;
};
struct Record {
 ExperimentPlan plan;
 State state{State::Draft};
 SandboxAttestation sandbox{};
 std::vector<BenchmarkEvidence> evidence;
 Evaluation evaluation{};
 std::string failure_reason;
};
enum class Status : std::uint8_t {
 Ok, InvalidPlan, ApprovalRequired, InvalidTransition, SandboxNotVerified,
 EvidenceRejected, EvidenceIncomplete, ResourceLimitInvalid
};
struct Result {
 Status status{Status::InvalidPlan};
 std::string message;
};
[[nodiscard]] Result validate_plan(const ExperimentPlan& plan) noexcept;
[[nodiscard]] Result approve(Record& record,bool explicit_user_approval);
[[nodiscard]] Result start(Record& record,const SandboxAttestation& attestation);
[[nodiscard]] Result add_evidence(Record& record,const BenchmarkEvidence& evidence);
[[nodiscard]] Result complete(Record& record,std::uint64_t actual_wall_time_ms,
 std::uint64_t peak_memory_bytes,std::uint32_t peak_cpu_threads);
[[nodiscard]] Result fail(Record& record,const std::string& reason);
[[nodiscard]] Result cancel(Record& record);
[[nodiscard]] const char* state_name(State) noexcept;
[[nodiscard]] const char* status_name(Status) noexcept;
[[nodiscard]] const char* decision_name(Decision) noexcept;
}
