// MTBSTUDIOX PRO | Hybrid Intelligence | P2 Algorithm Evaluation & Retirement Gate
// Deterministic metadata evaluator. It never deletes source or changes production selection.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::hi::patch06 {
enum class Lifecycle : std::uint8_t { Active, Challenger, Fallback, RetirementCandidate, Retired };
enum class Decision : std::uint8_t { KeepActive, KeepFallback, RunMoreTests, CandidateForReplacement, CandidateForRetirement, RejectChallenger, InvalidEvidence };
struct AlgorithmProfile {
    std::string algorithm_id{};
    std::string domain{};
    std::string version{};
    std::string compatibility_key{}; // Same inputs, outputs, determinism and semantic contract required.
    Lifecycle lifecycle{Lifecycle::Challenger};
};
struct BenchmarkEvidence {
    std::uint64_t sample_count{0};
    std::uint64_t baseline_samples{0};
    double quality_score{0.0};          // [0,1], higher is better.
    double latency_ms{0.0};              // lower is better.
    double peak_memory_mib{0.0};          // lower is better.
    double failure_rate{0.0};             // [0,1], lower is better.
    double determinism_score{0.0};        // [0,1], higher is better.
    double workload_coverage{0.0};        // [0,1], higher is better.
    bool correctness_passed{false};
    bool safety_passed{false};
    bool license_verified{false};
    bool reproducible{false};
};
struct EvaluationPolicy {
    std::uint64_t minimum_samples{30};
    double minimum_coverage{0.90};
    double minimum_determinism{0.999};
    double maximum_failure_rate{0.001};
    double maximum_quality_regression{0.005};
    double minimum_quality_gain{0.01};
    double maximum_latency_regression{0.05}; // Relative.
    double maximum_memory_regression{0.05};  // Relative.
};
struct Evaluation {
    Decision decision{Decision::InvalidEvidence};
    double quality_delta{0.0};
    double latency_delta_ratio{0.0};
    double memory_delta_ratio{0.0};
    std::string explanation{};
    [[nodiscard]] bool may_replace_active() const noexcept {
        return decision == Decision::CandidateForReplacement;
    }
};
[[nodiscard]] bool valid_evidence(const BenchmarkEvidence&) noexcept;
[[nodiscard]] Evaluation compare(const AlgorithmProfile& active,
    const BenchmarkEvidence& active_evidence, const AlgorithmProfile& challenger,
    const BenchmarkEvidence& challenger_evidence, const EvaluationPolicy& policy) noexcept;

// Retirement is deliberately a separate, explicit approval operation.
// This module only records the decision; it cannot delete files or rewrite registries.
struct RetirementApproval {
    bool owner_approved{false};
    bool replacement_verified{false};
    bool rollback_snapshot_exists{false};
    bool fallback_or_migration_verified{false};
};
[[nodiscard]] bool may_retire(const Evaluation& evaluation,
    const RetirementApproval& approval) noexcept;
[[nodiscard]] const char* to_string(Decision decision) noexcept;
} // namespace mtbx::hi::patch06
