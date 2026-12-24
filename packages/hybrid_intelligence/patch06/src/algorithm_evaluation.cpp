#include "mtbx/hi/algorithm_evaluation.hpp"
#include <cmath>
namespace mtbx::hi::patch06 {
namespace {
bool finite(double x) noexcept { return std::isfinite(x); }
double ratio(double candidate, double baseline) noexcept {
    if (baseline <= 0.0) return candidate <= 0.0 ? 0.0 : 1.0;
    return (candidate - baseline) / baseline;
}
}
bool valid_evidence(const BenchmarkEvidence& e) noexcept {
    return e.sample_count > 0u && finite(e.quality_score) && e.quality_score >= 0.0 &&
        e.quality_score <= 1.0 && finite(e.latency_ms) && e.latency_ms >= 0.0 &&
        finite(e.peak_memory_mib) && e.peak_memory_mib >= 0.0 &&
        finite(e.failure_rate) && e.failure_rate >= 0.0 && e.failure_rate <= 1.0 &&
        finite(e.determinism_score) && e.determinism_score >= 0.0 && e.determinism_score <= 1.0 &&
        finite(e.workload_coverage) && e.workload_coverage >= 0.0 && e.workload_coverage <= 1.0;
}
Evaluation compare(const AlgorithmProfile& active, const BenchmarkEvidence& a,
    const AlgorithmProfile& challenger, const BenchmarkEvidence& c,
    const EvaluationPolicy& p) noexcept {
    Evaluation out{};
    if (active.algorithm_id.empty() || challenger.algorithm_id.empty() ||
        active.algorithm_id == challenger.algorithm_id || active.domain.empty() ||
        active.domain != challenger.domain || active.compatibility_key.empty() ||
        active.compatibility_key != challenger.compatibility_key ||
        !valid_evidence(a) || !valid_evidence(c) || p.minimum_samples == 0u ||
        !finite(p.minimum_coverage) || p.minimum_coverage < 0.0 || p.minimum_coverage > 1.0 ||
        !finite(p.minimum_determinism) || p.minimum_determinism < 0.0 || p.minimum_determinism > 1.0 ||
        !finite(p.maximum_failure_rate) || p.maximum_failure_rate < 0.0 || p.maximum_failure_rate > 1.0 ||
        !finite(p.maximum_quality_regression) || p.maximum_quality_regression < 0.0 ||
        !finite(p.minimum_quality_gain) || p.minimum_quality_gain < 0.0 ||
        !finite(p.maximum_latency_regression) || p.maximum_latency_regression < 0.0 ||
        !finite(p.maximum_memory_regression) || p.maximum_memory_regression < 0.0) {
        out.decision = Decision::InvalidEvidence;
        out.explanation = "Invalid identity, compatibility contract, evidence, or policy.";
        return out;
    }
    out.quality_delta = c.quality_score - a.quality_score;
    out.latency_delta_ratio = ratio(c.latency_ms, a.latency_ms);
    out.memory_delta_ratio = ratio(c.peak_memory_mib, a.peak_memory_mib);
    if (!a.correctness_passed || !a.safety_passed || !a.license_verified ||
        !a.reproducible || !c.correctness_passed || !c.safety_passed ||
        !c.license_verified || !c.reproducible) {
        out.decision = Decision::RejectChallenger;
        out.explanation = "Correctness, safety, licence, or reproducibility gate failed.";
        return out;
    }
    if (c.sample_count < p.minimum_samples || a.sample_count < p.minimum_samples ||
        c.workload_coverage < p.minimum_coverage || a.workload_coverage < p.minimum_coverage ||
        c.determinism_score < p.minimum_determinism || a.determinism_score < p.minimum_determinism) {
        out.decision = Decision::RunMoreTests;
        out.explanation = "Insufficient samples, workload coverage, or determinism evidence.";
        return out;
    }
    if (c.failure_rate > p.maximum_failure_rate) {
        out.decision = Decision::RejectChallenger;
        out.explanation = "Challenger failure rate exceeds policy.";
        return out;
    }
    if (out.quality_delta < -p.maximum_quality_regression ||
        out.latency_delta_ratio > p.maximum_latency_regression ||
        out.memory_delta_ratio > p.maximum_memory_regression) {
        out.decision = Decision::KeepFallback;
        out.explanation = "Challenger regresses a protected quality, latency, or memory dimension; retain as fallback only if useful.";
        return out;
    }
    if (out.quality_delta >= p.minimum_quality_gain &&
        out.latency_delta_ratio <= p.maximum_latency_regression &&
        out.memory_delta_ratio <= p.maximum_memory_regression) {
        out.decision = Decision::CandidateForReplacement;
        out.explanation = "Evidence supports a replacement candidate; production switch still requires separate approval and staged rollout.";
        return out;
    }
    if (out.quality_delta <= -p.maximum_quality_regression) {
        out.decision = Decision::CandidateForRetirement;
        out.explanation = "Active algorithm is materially better on measured workload; challenger should not replace it.";
        return out;
    }
    out.decision = Decision::KeepActive;
    out.explanation = "No material, sufficiently evidenced improvement. Keep active algorithm.";
    return out;
}
bool may_retire(const Evaluation& e, const RetirementApproval& a) noexcept {
    return e.decision == Decision::CandidateForRetirement && a.owner_approved &&
        a.replacement_verified && a.rollback_snapshot_exists && a.fallback_or_migration_verified;
}
const char* to_string(Decision d) noexcept {
    switch (d) {
    case Decision::KeepActive: return "keep_active";
    case Decision::KeepFallback: return "keep_fallback";
    case Decision::RunMoreTests: return "run_more_tests";
    case Decision::CandidateForReplacement: return "candidate_for_replacement";
    case Decision::CandidateForRetirement: return "candidate_for_retirement";
    case Decision::RejectChallenger: return "reject_challenger";
    case Decision::InvalidEvidence: return "invalid_evidence";
    }
    return "unknown";
}
} // namespace mtbx::hi::patch06
