// MTBSTUDIOX PRO | Hybrid Intelligence | P2 Patch 09
// Storage-aware algorithm retirement with durable learning-before-delete ordering.
#pragma once
#include <cstdint>
#include <string>
namespace mtbx::hi::patch09 {
enum class EvidenceState : std::uint8_t { Missing=0, Insufficient, Verified };
enum class RetirementStatus : std::uint8_t { Retain=0, Eligible, BlockedPinned, BlockedUniqueCapability, BlockedDependency, BlockedEvidence, BlockedNoLesson, BlockedNoSpacePressure, LearningRecordFailed, LearningRecordUnverified, ArtifactRemovalFailed, Retired };
struct AlgorithmArtifact {
 std::string algorithm_id, version, artifact_uri, replacement_algorithm_id, replacement_version;
 std::uint64_t stored_bytes{0};
 bool pinned{false}, has_unique_capability{false}, required_by_active_dependency{false};
 bool replacement_available{false}, replacement_passed_regression_suite{false};
 bool replacement_is_strictly_better_for_declared_workload{false}, fallback_value_demonstrated{false};
 EvidenceState evidence{EvidenceState::Missing};
 std::string evidence_digest, workload_conditions, failure_or_replacement_reason, lesson;
};
struct RetirementPolicy { std::uint64_t storage_pressure_threshold_bytes{0}, minimum_reclaim_bytes{1}; bool require_storage_pressure{true}, retain_if_fallback_value{true}; };
struct LearningRecord {
 std::string algorithm_id, retired_version, replacement_id, replacement_version;
 std::string evidence_digest, workload_conditions, reason, lesson, restore_uri;
 std::uint64_t reclaimed_bytes{0};
};
struct RetirementDecision { RetirementStatus status{RetirementStatus::Retain}; std::string reason; [[nodiscard]] bool eligible() const noexcept { return status==RetirementStatus::Eligible; } };
struct RetirementResult { RetirementStatus status{RetirementStatus::Retain}; std::string learning_record_id; std::uint64_t reclaimed_bytes{0}; };
// Store must durably commit, read back and verify the learning record before deletion.
class IRetirementStore {
public:
 virtual ~IRetirementStore()=default;
 [[nodiscard]] virtual bool persist_learning_record(const LearningRecord&,std::string&,std::string&) noexcept=0;
 [[nodiscard]] virtual bool verify_learning_record(const std::string&,const std::string&) noexcept=0;
 [[nodiscard]] virtual bool remove_artifact(const std::string&) noexcept=0;
};
[[nodiscard]] RetirementDecision evaluate_retirement(const AlgorithmArtifact&,const RetirementPolicy&) noexcept;
[[nodiscard]] RetirementResult retire_algorithm(const AlgorithmArtifact&,const RetirementPolicy&,IRetirementStore&) noexcept;
} // namespace mtbx::hi::patch09
