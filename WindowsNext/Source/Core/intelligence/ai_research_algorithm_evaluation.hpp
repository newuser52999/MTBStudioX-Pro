#pragma once
// MTBStudioX Pro — research candidate to measured experiment bridge.
// It records measurements supplied by a benchmark runner; it does not execute algorithms.
#include "../mtb_ai_creative_experiment_ledger.hpp"
#include "ai_research_knowledge_extractor.hpp"

#include <cmath>
#include <cstdint>
#include <string>

namespace mtb::ai::v2::research {

struct BenchmarkRunEvidence {
    std::string experiment_id;
    std::string task_fingerprint;
    std::string algorithm_id;
    std::string algorithm_version;
    std::string benchmark_version;
    std::string implementation_source_revision;
    std::string hardware_profile;
    std::string runtime_configuration;
    std::string input_fingerprint;
    std::uint64_t random_seed = 0;
    std::string toolchain_fingerprint;
    std::string measurement_protocol;
    std::string output_hash;
    std::uint64_t elapsed_milliseconds = 0;
    std::uint64_t peak_memory_bytes = 0;
    creative::ExperimentOutcome outcome = creative::ExperimentOutcome::Failed;
    creative::QualityVector quality;
    std::string failure_lesson;
};

struct BenchmarkIngestionResult {
    bool accepted = false;
    std::string reason;
};

inline BenchmarkIngestionResult record_benchmark_evidence(
    const ExtractedResearchCandidate& research,
    const BenchmarkRunEvidence& run,
    creative::CreativeExperimentLedger& ledger) {

    if (research.body.empty() || research.fingerprint.empty() ||
        research.source.source_url.empty() || research.source.source_content_sha256.size() != 64) {
        return {false, "Research candidate lacks content identity or source evidence."};
    }
    if (run.experiment_id.empty() || run.task_fingerprint.empty() ||
        run.algorithm_id.empty() || run.algorithm_version.empty() ||
        run.benchmark_version.empty() || run.implementation_source_revision.empty() ||
        run.hardware_profile.empty() || run.runtime_configuration.empty() ||
        run.input_fingerprint.empty() || run.toolchain_fingerprint.empty() ||
        run.measurement_protocol.empty()) {
        return {false, "Benchmark reproduction contract is incomplete."};
    }
    if (run.outcome == creative::ExperimentOutcome::Succeeded &&
        (run.output_hash.empty() || run.failure_lesson.size() > 2048)) {
        return {false, "Successful benchmark requires an output hash; lesson exceeds bound."};
    }
    const auto finite_unit = [](double v) {
        return std::isfinite(v) && v >= 0.0 && v <= 1.0;
    };
    const double values[] = {run.quality.visual_quality, run.quality.structural_quality,
        run.quality.functional_quality, run.quality.performance_score,
        run.quality.resource_efficiency};
    for (double value : values)
        if (!finite_unit(value)) return {false, "Quality metric must be finite and within [0,1]."};

    creative::ExperimentRecord record;
    record.experiment_id = run.experiment_id;
    record.task_fingerprint = run.task_fingerprint;
    record.algorithm_id = run.algorithm_id;
    record.algorithm_version = run.algorithm_version;
    record.benchmark_version = run.benchmark_version;
    record.source_revision = run.implementation_source_revision;
    record.hardware_profile = run.hardware_profile;
    record.runtime_configuration = run.runtime_configuration;
    record.input_fingerprint = run.input_fingerprint;
    record.random_seed = run.random_seed;
    record.toolchain_fingerprint = run.toolchain_fingerprint;
    record.measurement_protocol = run.measurement_protocol;
    record.output_hash = run.output_hash;
    record.evidence_reference = research.source.source_url +
        "#sha256=" + research.source.source_content_sha256 +
        "&candidate=" + research.fingerprint;
    record.lesson = run.failure_lesson;
    record.outcome = run.outcome;
    record.quality = run.quality;
    record.elapsed_milliseconds = run.elapsed_milliseconds;
    record.peak_memory_bytes = run.peak_memory_bytes;

    if (!ledger.add(record))
        return {false, "Experiment ledger rejected the record (invalid fields, duplicate ID or capacity)."};
    return {true, "Measured run recorded with research provenance; selection still requires comparable baseline evidence."};
}

struct AlgorithmReviewResult {
    bool eligible_for_review = false;
    creative::ExperimentComparison comparison;
    std::string reason;
};

inline AlgorithmReviewResult evaluate_against_baseline(
    const creative::CreativeExperimentLedger& ledger,
    const std::string& candidate_algorithm,
    const std::string& baseline_algorithm,
    const std::string& task_fingerprint,
    const std::string& benchmark_version,
    const creative::ExperimentPolicy& policy) {
    AlgorithmReviewResult result;
    result.comparison = ledger.compare(candidate_algorithm, baseline_algorithm,
        task_fingerprint, benchmark_version);
    result.eligible_for_review = ledger.eligible_for_review(candidate_algorithm,
        baseline_algorithm, task_fingerprint, benchmark_version, policy, &result.reason);
    if (result.eligible_for_review)
        result.reason = "Evidence meets review thresholds. This is review eligibility only, not automatic production promotion.";
    else if (result.reason.empty())
        result.reason = result.comparison.reason;
    return result;
}

} // namespace mtb::ai::v2::research
