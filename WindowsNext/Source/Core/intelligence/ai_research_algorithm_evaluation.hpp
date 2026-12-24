#pragma once
// MTBStudioX Pro — research candidate to measured experiment bridge.
// It records measurements supplied by a benchmark runner; it does not execute algorithms.
#include "../mtb_ai_creative_experiment_ledger.hpp"
#include "ai_research_knowledge_extractor.hpp"
#include "ai_knowledge_learning.hpp"
#include <locale>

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

struct SavedAlgorithmReview {
    AlgorithmReviewResult review;
    std::string record_id;
    bool persisted = false;
};

// Recompute from the ledger instead of trusting a caller-supplied verdict.
// Review eligibility is a screening result. It cannot promote an implementation.
inline SavedAlgorithmReview persist_algorithm_review(
    const creative::CreativeExperimentLedger& ledger,
    const std::string& candidate, const std::string& baseline,
    const std::string& task, const std::string& benchmark,
    const creative::ExperimentPolicy& policy, StudioDomain studio,
    EnhancedEpisodicMemoryStore& store, const std::filesystem::path& path,
    std::uint64_t tick) {
    SavedAlgorithmReview result;
    result.review = evaluate_against_baseline(ledger, candidate, baseline, task, benchmark, policy);
    const auto& comparison = result.review.comparison;
    if (!comparison.comparable || !creative::CreativeExperimentLedger::valid_policy(policy))
        return result;

    const auto a = ledger.assess(candidate, task, benchmark);
    const auto b = ledger.assess(baseline, task, benchmark);
    AlgorithmLearningRecord entry;
    entry.studio = studio;
    entry.algorithm_id = candidate;
    entry.profile_name = task;
    entry.outcome = LearningOutcome::Partial;
    entry.verified = false;
    entry.tick = tick;
    entry.metric_name = "score_difference_lower_bound_95";
    entry.metric_value = comparison.lower_confidence_bound_95;
    entry.benchmark_evidence = BenchmarkEvidenceKind::Estimated;
    entry.tags = {"algorithm-comparison", result.review.eligible_for_review ?
        "review-eligible" : "review-rejected"};

    std::ostringstream details;
    details.imbue(std::locale::classic());
    details << std::setprecision(17) << "baseline=" << baseline
            << "; review_eligible=" << (result.review.eligible_for_review ? "yes" : "no")
            << "; candidate_mean=" << comparison.candidate_mean
            << "; baseline_mean=" << comparison.baseline_mean
            << "; successful_samples=" << a.successes << "/" << b.successes
            << "; candidate_failures=" << a.failures << "; candidate_partials=" << a.partials
            << "; candidate_cancelled=" << a.cancelled << "; baseline_failures=" << b.failures
            << "; baseline_partials=" << b.partials << "; baseline_cancelled=" << b.cancelled
            << "; " << result.review.reason;
    entry.why_explanation = details.str();
    std::ostringstream conditions;
    conditions.imbue(std::locale::classic());
    conditions << std::setprecision(17) << "hardware=" << a.hardware_profile
               << "; runtime=" << a.runtime_configuration << "; benchmark=" << benchmark
               << "; input=" << a.input_fingerprint << "; seed=" << a.random_seed
               << "; toolchain=" << a.toolchain_fingerprint << "; protocol=" << a.measurement_protocol
               << "; min_samples=" << policy.minimum_samples << "; min_gain=" << policy.minimum_improvement
               << "; max_failure_rate=" << policy.maximum_failure_rate
               << "; max_variance=" << policy.maximum_score_variance;
    entry.parameters_summary = conditions.str();
    entry.licence = "Consult the linked experiment sources before reusing code.";
    entry.provenance = "candidate=" + a.implementation_version + "@" + a.source_revision +
        "; baseline=" + b.implementation_version + "@" + b.source_revision;
    for (const auto& run : ledger.records()) {
        if ((run.algorithm_id != candidate && run.algorithm_id != baseline) ||
            run.task_fingerprint != task || run.benchmark_version != benchmark) continue;
        entry.provenance += (run.algorithm_id == candidate ? "; candidate_run=" : "; baseline_run=") +
            run.experiment_id + " " + run.evidence_reference;
        if (entry.provenance.size() > 65536) return result;
    }
    const std::string identity = std::to_string(static_cast<unsigned>(studio)) + "|" +
        candidate + "|" + baseline + "|" + task + "|" + entry.parameters_summary + "|" + entry.provenance;
    entry.id = "comparison:" + learning_detail::hex64(learning_detail::fnv1a64(identity));
    result.record_id = entry.id;
    std::size_t changed = 0;
    result.persisted = store.record_and_save({std::move(entry)}, path, changed);
    return result;
}

} // namespace mtb::ai::v2::research
