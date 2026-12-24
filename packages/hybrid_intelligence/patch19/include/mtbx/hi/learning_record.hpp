#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>

namespace mtbx::hi::learning {

enum class Outcome : std::uint8_t { Unknown = 0, Success, Failure, Mixed };
enum class FailureClass : std::uint8_t {
    None = 0, Correctness, Stability, Performance, Memory, Compatibility,
    Licence, Security, Other
};
enum class EvidenceKind : std::uint8_t { Unknown = 0, Observation, Reproduced, Verified };
enum class ImplementationState : std::uint8_t {
    Experimental = 0, Candidate, Verified, ProductionApproved, Deprecated, Retired
};

struct Measurement {
    std::string metric;
    double value{0.0};
    std::string unit;
    std::uint32_t sample_count{0};
};

struct LearningRecord {
    std::uint32_t schema_version{1};
    std::string record_id;
    std::string algorithm_name;
    std::string algorithm_version;
    std::string source_commit_or_hash;
    std::string workload;
    std::string environment;
    std::string expected_result;
    std::string observed_result;
    std::string reproduction_reference;
    std::string root_cause;
    std::string useful_lesson;
    std::string limitations;
    std::string licence;
    std::string author_or_source;
    Outcome outcome{Outcome::Unknown};
    FailureClass failure_class{FailureClass::None};
    EvidenceKind evidence{EvidenceKind::Unknown};
    double root_cause_confidence{0.0};
    Measurement measurement{};
};

struct Validation {
    bool valid{false};
    std::string reason;
};

[[nodiscard]] inline bool has_text(std::string_view value) noexcept {
    return !value.empty();
}

[[nodiscard]] inline Validation validate(const LearningRecord& record) {
    if (record.schema_version != 1) return {false, "unsupported schema version"};
    if (!has_text(record.record_id)) return {false, "record_id is required"};
    if (!has_text(record.algorithm_name) || !has_text(record.algorithm_version))
        return {false, "algorithm name and version are required"};
    if (!has_text(record.source_commit_or_hash)) return {false, "source identity is required"};
    if (!has_text(record.workload) || !has_text(record.environment))
        return {false, "workload and environment are required"};
    if (!has_text(record.expected_result) || !has_text(record.observed_result))
        return {false, "expected and observed results are required"};
    if (!has_text(record.useful_lesson)) return {false, "durable lesson is required"};
    if (!has_text(record.licence) || !has_text(record.author_or_source))
        return {false, "licence and provenance are required"};
    if (record.outcome == Outcome::Unknown) return {false, "outcome must be classified"};
    if (record.evidence == EvidenceKind::Unknown) return {false, "evidence strength must be classified"};
    if (!std::isfinite(record.root_cause_confidence) ||
        record.root_cause_confidence < 0.0 || record.root_cause_confidence > 1.0)
        return {false, "root-cause confidence must be within [0,1]"};
    if (record.outcome == Outcome::Failure && record.failure_class == FailureClass::None)
        return {false, "failure records require a failure class"};
    if (!record.measurement.metric.empty()) {
        if (!has_text(record.measurement.unit) || record.measurement.sample_count == 0 ||
            !std::isfinite(record.measurement.value))
            return {false, "measurements require units and a nonzero sample count"};
    }
    return {true, "valid"};
}

struct RetirementGate {
    bool dependants_reviewed{false};
    bool replacement_correctness_passed{false};
    bool regression_suite_passed{false};
    bool comparative_evidence_recorded{false};
    bool rollback_reference_retained{false};
    bool reviewer_approved{false};
};

[[nodiscard]] inline bool may_retire(const RetirementGate& gate) noexcept {
    return gate.dependants_reviewed && gate.replacement_correctness_passed &&
           gate.regression_suite_passed && gate.comparative_evidence_recorded &&
           gate.rollback_reference_retained && gate.reviewer_approved;
}

} // namespace mtbx::hi::learning
