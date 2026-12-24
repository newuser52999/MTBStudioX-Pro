// MTBSTUDIOX PRO | Hybrid Intelligence | P2 Patch 09
// Storage-aware algorithm retirement with durable learning-before-delete ordering.
// C++20, standard library only. No automatic model-weight updates.
#pragma once
#include <cstdint>
#include <string>
namespace mtbx::hi::patch09 {
enum class EvidenceState : std::uint8_t { Missing=0, Insufficient, Verified };
enum class RetirementStatus : std::uint8_t {
    Retain=0, Eligible, BlockedPinned, BlockedUniqueCapability, BlockedDependency,
    BlockedEvidence, BlockedNoLesson, BlockedNoSpacePressure, LearningRecordFailed,
    LearningRecordUnverified, ArtifactRemovalFailed, Retired
};
struct AlgorithmArtifact {
    std::string algorithm_id;
    std::string version;
    std::string artifact_uri;
    std::uint64_t stored_bytes{0};
    bool pinned{false};
    bool has_unique_capability{false};
    bool required_by_active_dependency{false};
    bool replacement_available{false};
    bool replacement_passed_regression_suite{false};
    bool replacement_is_strictly_better_for_declared_workload{false};
    bool fallback_value_demonstrated{false};
    EvidenceState evidence{EvidenceState::Missing};
    std::string evidence_digest;
    std::string workload_conditions;
    std::string failure_or_replacement_reason;
    std::string lesson;
};
struct RetirementPolicy {
    std::uint64_t storage_pressure_threshold_bytes{0};
    std::uint64_t minimum_reclaim_bytes{1};
    bool require_storage_pressure{true};
    bool retain_if_fallback_value{true};
};
struct LearningRecord {
    std::string algorithm_id;
    std::string retired_version;
    std::string replacement_id;
    std::string replacement_version;
    std::string evidence_digest;
    std::string workload_conditions;
    std::string reason;
    std::string lesson;
    std::string restore_uri;
    std::uint64_t reclaimed_bytes{0};
};
struct RetirementDecision {
    RetirementStatus status{RetirementStatus::Retain};
    std::string reason;
    [[nodiscard]] bool eligible() const noexcept { return status==RetirementStatus::Eligible; }
};
struct RetirementResult {
    RetirementStatus status{RetirementStatus::Retain};
    std::string learning_record_id;
    std::uint64_t reclaimed_bytes{0};
};
// Implementations must commit the learning record durably, read it back and verify its
// digest before remove_artifact is allowed. remove_artifact must be idempotent.
class IRetirementStore {
public:
    virtual ~IRetirementStore()=default;
    [[nodiscard]] virtual bool persist_learning_record(const LearningRecord&,std::string& record_id,std::string& digest) noexcept=0;
    [[nodiscard]] virtual bool verify_learning_record(const std::string& record_id,const std::string& expected_digest) noexcept=0;
    [[nodiscard]] virtual bool remove_artifact(const std::string& artifact_uri) noexcept=0;
};
[[nodiscard]] RetirementDecision evaluate_retirement(const AlgorithmArtifact&,const RetirementPolicy&) noexcept;
[[nodiscard]] RetirementResult retire_algorithm(const AlgorithmArtifact&,const RetirementPolicy&,IRetirementStore&) noexcept;
} // namespace mtbx::hi::patch09
