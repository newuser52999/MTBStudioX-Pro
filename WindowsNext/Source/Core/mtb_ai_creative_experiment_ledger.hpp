#pragma once
// MTBStudioX Pro — evidence-backed creative algorithm experiment ledger.
// C++17, header-only. Records comparisons; it does not train models, execute
// generators, or automatically promote algorithms into production.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace mtb::ai::creative {

enum class ExperimentOutcome : std::uint8_t { Succeeded, Partial, Failed, Cancelled };
enum class AlgorithmDisposition : std::uint8_t { Candidate, Experimental, Verified, Deprecated };

struct QualityVector {
    double visual_quality = 0.0;
    double structural_quality = 0.0;
    double functional_quality = 0.0;
    double performance_score = 0.0;
    double resource_efficiency = 0.0;
};
struct ExperimentRecord {
    std::string experiment_id;
    std::string task_fingerprint;
    std::string algorithm_id;
    std::string algorithm_version;
    std::string benchmark_version;
    std::string source_revision;
    std::string hardware_profile = "unspecified";
    std::string runtime_configuration = "unspecified";
    // Reproduction contract: deterministic input/seed, build toolchain and
    // measurement protocol. "unspecified" is retained for legacy records but
    // cannot qualify a run for algorithm review.
    std::string input_fingerprint = "unspecified";
    std::uint64_t random_seed = 0;
    std::string toolchain_fingerprint = "unspecified";
    std::string measurement_protocol = "unspecified";
    std::string output_hash;
    std::string evidence_reference;
    std::string lesson;
    ExperimentOutcome outcome = ExperimentOutcome::Failed;
    QualityVector quality;
    std::uint64_t elapsed_milliseconds = 0;
    std::uint64_t peak_memory_bytes = 0;
};
struct AlgorithmAssessment {
    std::string algorithm_id;
    AlgorithmDisposition disposition = AlgorithmDisposition::Candidate;
    std::size_t samples = 0;
    std::size_t successes = 0;
    std::size_t partials = 0;
    std::size_t failures = 0;
    std::size_t cancelled = 0;
    bool mixed_implementation = false;
    bool mixed_hardware_configuration = false;
    bool mixed_reproduction_contract = false;
    bool reproducible = false;
    std::string implementation_version;
    std::string source_revision;
    std::string hardware_profile;
    std::string runtime_configuration;
    std::string input_fingerprint;
    std::uint64_t random_seed = 0;
    std::string toolchain_fingerprint;
    std::string measurement_protocol;
    double mean_score = 0.0;
    double score_variance = 0.0;
    std::vector<std::string> lessons;
    std::vector<std::string> warnings;
};
struct ExperimentComparison {
    bool comparable = false;
    std::string reason;
    double candidate_mean = 0.0;
    double baseline_mean = 0.0;
    double difference = 0.0;
    double standard_error = 0.0;
    double lower_confidence_bound_95 = 0.0;
    std::size_t candidate_samples = 0;
    std::size_t baseline_samples = 0;
};

struct ExperimentPolicy {
    std::size_t minimum_samples = 5;
    double minimum_improvement = 0.02;
    double maximum_failure_rate = 0.10;
    double maximum_score_variance = 0.04;
};

class CreativeExperimentLedger {
    static constexpr std::size_t kMaxExperiments = 65536;
    static constexpr std::size_t kMaxText = 2048;
    std::vector<ExperimentRecord> records_;

    static bool bounded(const std::string& s, std::size_t max, bool required = true) {
        return (!required || !s.empty()) && s.size() <= max;
    }
    static bool valid_quality(const QualityVector& q) {
        const double values[] = {q.visual_quality, q.structural_quality,
            q.functional_quality, q.performance_score, q.resource_efficiency};
        for (const auto value : values)
            if (!std::isfinite(value) || value < 0.0 || value > 1.0) return false;
        return true;
    }
    static double score(const QualityVector& q) {
        // Fixed, documented weighting; task-specific benchmark versions prevent
        // comparing scores produced under different evaluation definitions.
        return q.visual_quality * 0.25 + q.structural_quality * 0.25 +
            q.functional_quality * 0.25 + q.performance_score * 0.15 +
            q.resource_efficiency * 0.10;
    }

    // Two-sided 95% Student-t critical values, indexed by degrees of freedom
    // 1..30. For larger samples use the df=30 upper bound rather than the
    // asymptotic normal value. Using min(nA,nB)-1 is conservative
    // relative to the Welch-Satterthwaite degrees of freedom.
    static double t_critical_95(std::size_t df) {
        static constexpr double values[] = {
            0.0, 12.706, 4.303, 3.182, 2.776, 2.571, 2.447, 2.365,
            2.306, 2.262, 2.228, 2.201, 2.179, 2.160, 2.145, 2.131,
            2.120, 2.110, 2.101, 2.093, 2.086, 2.080, 2.074, 2.069,
            2.064, 2.060, 2.056, 2.052, 2.048, 2.045, 2.042
        };
        return values[std::min<std::size_t>(df, 30)] + 0.001;
    }

public:
    const std::vector<ExperimentRecord>& records() const noexcept { return records_; }

    bool add(const ExperimentRecord& record) {
        if (!bounded(record.experiment_id, 128) ||
            !bounded(record.task_fingerprint, 256) ||
            !bounded(record.algorithm_id, 256) ||
            !bounded(record.algorithm_version, 128) ||
            !bounded(record.benchmark_version, 128) ||
            !bounded(record.source_revision, 128) ||
            !bounded(record.hardware_profile, 256) ||
            !bounded(record.runtime_configuration, 256) ||
            !bounded(record.input_fingerprint, 256) ||
            !bounded(record.toolchain_fingerprint, 256) ||
            !bounded(record.measurement_protocol, 256) ||
            !bounded(record.output_hash, 256) ||
            !bounded(record.evidence_reference, 1024) ||
            !bounded(record.lesson, kMaxText, false) ||
            !valid_quality(record.quality) ||
            static_cast<unsigned>(record.outcome) > static_cast<unsigned>(ExperimentOutcome::Cancelled) ||
            records_.size() >= kMaxExperiments) return false;
        for (const auto& old : records_)
            if (old.experiment_id == record.experiment_id) return false;
        if (record.outcome == ExperimentOutcome::Succeeded &&
            (record.output_hash.empty() || record.evidence_reference.empty())) return false;
        records_.push_back(record);
        return true;
    }

    AlgorithmAssessment assess(const std::string& algorithm_id,
                               const std::string& task_fingerprint,
                               const std::string& benchmark_version) const {
        AlgorithmAssessment result;
        result.algorithm_id = algorithm_id;
        double squared_deviations = 0.0;
        for (const auto& record : records_) {
            if (record.algorithm_id != algorithm_id ||
                record.task_fingerprint != task_fingerprint ||
                record.benchmark_version != benchmark_version) continue;
            if (result.samples == 0) {
                result.implementation_version = record.algorithm_version;
                result.source_revision = record.source_revision;
                result.hardware_profile = record.hardware_profile;
                result.runtime_configuration = record.runtime_configuration;
                result.input_fingerprint = record.input_fingerprint;
                result.random_seed = record.random_seed;
                result.toolchain_fingerprint = record.toolchain_fingerprint;
                result.measurement_protocol = record.measurement_protocol;
            } else {
                if (result.implementation_version != record.algorithm_version ||
                    result.source_revision != record.source_revision)
                    result.mixed_implementation = true;
                if (result.hardware_profile != record.hardware_profile ||
                    result.runtime_configuration != record.runtime_configuration)
                    result.mixed_hardware_configuration = true;
                if (result.input_fingerprint != record.input_fingerprint ||
                    result.random_seed != record.random_seed ||
                    result.toolchain_fingerprint != record.toolchain_fingerprint ||
                    result.measurement_protocol != record.measurement_protocol)
                    result.mixed_reproduction_contract = true;
            }
            ++result.samples;
            if (record.outcome == ExperimentOutcome::Succeeded) {
                ++result.successes;
                const double value = score(record.quality);
                // Welford's update avoids cancellation for near-identical scores.
                const double delta = value - result.mean_score;
                result.mean_score += delta / static_cast<double>(result.successes);
                squared_deviations += delta * (value - result.mean_score);
            } else if (record.outcome == ExperimentOutcome::Partial) {
                ++result.partials;
            } else if (record.outcome == ExperimentOutcome::Failed) {
                ++result.failures;
            } else if (record.outcome == ExperimentOutcome::Cancelled) {
                ++result.cancelled;
            }
            if (!record.lesson.empty() &&
                std::find(result.lessons.begin(), result.lessons.end(), record.lesson) == result.lessons.end())
                result.lessons.push_back(record.lesson);
        }
        if (result.successes != 0) {
            result.score_variance = squared_deviations / static_cast<double>(result.successes);
        }
        if (result.samples == 0)
            result.warnings.push_back("No comparable experiment evidence exists.");
        if (result.mixed_implementation)
            result.warnings.push_back("Evidence spans multiple algorithm versions or source revisions; split the benchmark before comparing or reviewing.");
        if (result.mixed_hardware_configuration)
            result.warnings.push_back("Evidence spans multiple hardware profiles or runtime configurations; split the benchmark before comparing or reviewing.");
        if (result.mixed_reproduction_contract)
            result.warnings.push_back("Evidence spans different inputs, random seeds, toolchains or measurement protocols; split the benchmark before comparing or reviewing.");
        result.reproducible = result.samples != 0 && !result.mixed_reproduction_contract &&
            !result.mixed_implementation && !result.mixed_hardware_configuration &&
            result.hardware_profile != "unspecified" && result.runtime_configuration != "unspecified" &&
            result.source_revision != "unspecified" && result.implementation_version != "unspecified" &&
            result.input_fingerprint != "unspecified" && result.toolchain_fingerprint != "unspecified" &&
            result.measurement_protocol != "unspecified";
        if (!result.reproducible)
            result.warnings.push_back("Reproduction metadata is incomplete; this evidence cannot qualify for algorithm review.");
        if (result.partials != 0)
            result.warnings.push_back("Partial outcomes are retained and are not counted as successes.");
        if (result.failures != 0)
            result.warnings.push_back("Failed outcomes and lessons must be reviewed before selection.");
        if (result.cancelled != 0)
            result.warnings.push_back("Cancelled experiments are retained but excluded from completed-run failure-rate calculations.");
        return result;
    }

    ExperimentComparison compare(const std::string& candidate,
                                 const std::string& baseline,
                                 const std::string& task_fingerprint,
                                 const std::string& benchmark_version) const {
        ExperimentComparison result;
        const auto a = assess(candidate, task_fingerprint, benchmark_version);
        const auto b = assess(baseline, task_fingerprint, benchmark_version);
        result.candidate_samples = a.successes;
        result.baseline_samples = b.successes;
        if (a.mixed_implementation || b.mixed_implementation) {
            result.reason = "Mixed algorithm versions or source revisions cannot be pooled into one comparison.";
            return result;
        }
        if (a.mixed_hardware_configuration || b.mixed_hardware_configuration) {
            result.reason = "Mixed hardware profiles or runtime configurations cannot be pooled into one comparison.";
            return result;
        }
        if (a.hardware_profile != b.hardware_profile ||
            a.runtime_configuration != b.runtime_configuration) {
            result.reason = "Candidate and baseline must use the same hardware profile and runtime configuration.";
            return result;
        }
        if (a.mixed_reproduction_contract || b.mixed_reproduction_contract) {
            result.reason = "Mixed reproduction contracts cannot be pooled into one comparison.";
            return result;
        }
        if (a.input_fingerprint != b.input_fingerprint ||
            a.random_seed != b.random_seed ||
            a.toolchain_fingerprint != b.toolchain_fingerprint ||
            a.measurement_protocol != b.measurement_protocol) {
            result.reason = "Candidate and baseline must use the same input, seed, toolchain and measurement protocol.";
            return result;
        }
        if (!a.reproducible || !b.reproducible) {
            result.reason = "Complete reproduction metadata is required for a comparable benchmark.";
            return result;
        }
        if (candidate == baseline || a.successes < 2 || b.successes < 2) {
            result.reason = "Distinct algorithms with at least two successful samples each are required to estimate uncertainty.";
            return result;
        }
        result.candidate_mean = a.mean_score;
        result.baseline_mean = b.mean_score;
        result.difference = a.mean_score - b.mean_score;
        // Convert population variances retained by assess() to unbiased sample
        // variances before estimating uncertainty in the difference of means.
        const double var_a = a.successes > 1
            ? a.score_variance * static_cast<double>(a.successes) /
                static_cast<double>(a.successes - 1) : 0.0;
        const double var_b = b.successes > 1
            ? b.score_variance * static_cast<double>(b.successes) /
                static_cast<double>(b.successes - 1) : 0.0;
        result.standard_error = std::sqrt(var_a / static_cast<double>(a.successes) +
            var_b / static_cast<double>(b.successes));
        const auto df = std::min(a.successes, b.successes) - 1;
        result.lower_confidence_bound_95 = result.difference -
            t_critical_95(df) * result.standard_error;
        result.comparable = true;
        result.reason = "Comparable scores include a conservative two-sided 95% Student-t lower confidence bound.";
        return result;
    }

    static bool valid_policy(const ExperimentPolicy& policy) {
        return !(policy.minimum_samples == 0 || policy.minimum_samples > kMaxExperiments ||
            !std::isfinite(policy.minimum_improvement) ||
            policy.minimum_improvement < 0.0 || policy.minimum_improvement > 1.0 ||
            !std::isfinite(policy.maximum_failure_rate) ||
            policy.maximum_failure_rate < 0.0 || policy.maximum_failure_rate > 1.0 ||
            !std::isfinite(policy.maximum_score_variance) ||
            policy.maximum_score_variance < 0.0 || policy.maximum_score_variance > 0.25);
    }

    bool eligible_for_review(const std::string& candidate,
                             const std::string& baseline,
                             const std::string& task_fingerprint,
                             const std::string& benchmark_version,
                             const ExperimentPolicy& policy,
                             std::string* reason = nullptr) const {
        auto fail = [&](const char* why) { if (reason) *reason = why; return false; };
        // Reject malformed policy values before any evidence comparison. NaN
        // thresholds make ordinary relational checks false and could otherwise
        // accidentally permit a weak candidate.
        if (!valid_policy(policy))
            return fail("Experiment review policy contains invalid thresholds.");
        const auto comparison = compare(candidate, baseline, task_fingerprint, benchmark_version);
        if (!comparison.comparable) return fail("Insufficient comparable baseline or candidate evidence.");
        if (comparison.candidate_samples < policy.minimum_samples ||
            comparison.baseline_samples < policy.minimum_samples)
            return fail("Minimum successful sample count not met.");
        const auto assessment = assess(candidate, task_fingerprint, benchmark_version);
        if (!assessment.reproducible)
            return fail("Candidate evidence lacks a complete reproduction contract.");
        const auto completed_samples = assessment.successes + assessment.partials + assessment.failures;
        // Cancelled runs remain in the ledger and are surfaced as warnings, but
        // are not completed attempts and must not dilute the failure rate.
        const double failure_rate = completed_samples == 0 ? 1.0 :
            static_cast<double>(assessment.failures) / static_cast<double>(completed_samples);
        if (failure_rate > policy.maximum_failure_rate)
            return fail("Candidate failure rate exceeds policy.");
        if (assessment.score_variance > policy.maximum_score_variance)
            return fail("Candidate score variance exceeds policy.");
        if (comparison.lower_confidence_bound_95 < policy.minimum_improvement)
            return fail("The 95% lower confidence bound does not meet the configured improvement threshold.");
        if (reason) reason->clear();
        return true;
    }
};

} // namespace mtb::ai::creative
