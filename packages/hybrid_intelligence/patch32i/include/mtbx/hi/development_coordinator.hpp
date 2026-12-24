#pragma once
#include <cstdint>
#include <string>
namespace mtbx::hi::coordinator {
enum class Stage : std::uint8_t {
 Draft, ResearchReady, CandidateReady, BuildPassed, TestsPassed,
 Benchmarked, LearningRecorded, AwaitingIntegrationApproval,
 ApprovedForIntegration, Rejected, Failed, Cancelled
};
enum class Status : std::uint8_t {
 Ok, InvalidTransition, MissingEvidence, ApprovalRequired, InvalidInput,
 PolicyViolation
};
struct Policy {
 bool internet_enabled{false};
 bool external_ai_enabled{false};
 bool paid_services_enabled{false};
 bool production_write_enabled{false};
};
struct Evidence {
 std::string research_ref;
 std::string licence_ref;
 std::string source_commit;
 std::string build_ref;
 std::string correctness_ref;
 std::string benchmark_ref;
 std::string learning_ref;
 std::string failure_lesson_ref;
 bool licence_approved{false};
 bool correctness_passed{false};
 bool benchmark_comparable{false};
};
struct Run {
 std::string run_id;
 std::string baseline_id;
 std::string candidate_id;
 std::string workload_id;
 Policy policy{};
 Evidence evidence{};
 Stage stage{Stage::Draft};
 bool research_used_network{false};
 bool integration_approved{false};
 std::string decision_reason;
};
struct Result { Status status{Status::InvalidInput}; std::string message; };
[[nodiscard]] Result validate(const Run& run) noexcept;
[[nodiscard]] Result mark_research_ready(Run& run,const std::string& reference,bool used_network);
[[nodiscard]] Result mark_candidate_ready(Run& run,const std::string& source_commit,const std::string& licence_ref,bool licence_approved);
[[nodiscard]] Result mark_build_passed(Run& run,const std::string& build_ref);
[[nodiscard]] Result mark_tests_passed(Run& run,const std::string& correctness_ref,bool passed);
[[nodiscard]] Result mark_benchmarked(Run& run,const std::string& benchmark_ref,bool comparable);
[[nodiscard]] Result record_learning(Run& run,const std::string& learning_ref,const std::string& failure_lesson_ref);
[[nodiscard]] Result request_integration(Run& run);
[[nodiscard]] Result approve_integration(Run& run,bool explicit_user_approval);
[[nodiscard]] Result reject(Run& run,const std::string& reason);
[[nodiscard]] Result fail(Run& run,const std::string& reason);
[[nodiscard]] Result cancel(Run& run);
[[nodiscard]] const char* stage_name(Stage) noexcept;
}
