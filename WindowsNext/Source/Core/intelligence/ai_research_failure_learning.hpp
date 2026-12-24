#pragma once
// MTBStudioX Pro — evidence-only algorithm failure analysis and durable lesson capture.
// Summaries report observed outcomes; they do not infer root causes or modify production code.
#include "../mtb_ai_creative_experiment_ledger.hpp"
#include "ai_knowledge_learning.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace mtb::ai::v2::research {

struct FailureLearningSummary {
    std::string algorithm_id;
    std::string task_fingerprint;
    std::string benchmark_version;
    std::string implementation_version;
    std::string source_revision;
    std::string hardware_profile;
    std::string runtime_configuration;
    std::size_t total_runs = 0;
    std::size_t successes = 0;
    std::size_t partials = 0;
    std::size_t failures = 0;
    std::size_t cancelled = 0;
    double failure_rate = 0.0;
    double mean_elapsed_ms = 0.0;
    double mean_peak_memory_bytes = 0.0;
    double mean_visual_quality = 0.0;
    double mean_structural_quality = 0.0;
    double mean_functional_quality = 0.0;
    double mean_performance_score = 0.0;
    double mean_resource_efficiency = 0.0;
    std::vector<std::string> observed_lessons;
    std::vector<std::string> experiment_ids;
    std::vector<std::string> evidence_references;
    std::vector<std::string> observed_signals;
};

class FailureLearningAnalyzer final {
public:
    std::vector<FailureLearningSummary> analyze(
        const creative::CreativeExperimentLedger& ledger,
        const std::string& algorithm_id,
        const std::string& task_fingerprint,
        const std::string& benchmark_version) const {

        FailureLearningSummary s;
        s.algorithm_id = algorithm_id;
        s.task_fingerprint = task_fingerprint;
        s.benchmark_version = benchmark_version;
        double elapsed = 0.0, memory = 0.0;
        double visual = 0.0, structural = 0.0, functional = 0.0;
        double performance = 0.0, resource = 0.0;
        std::size_t measured_quality = 0;
        for (const auto& r : ledger.records()) {
            if (r.algorithm_id != algorithm_id ||
                r.task_fingerprint != task_fingerprint ||
                r.benchmark_version != benchmark_version) continue;
            if (s.total_runs == 0) {
                s.implementation_version = r.algorithm_version;
                s.source_revision = r.source_revision;
                s.hardware_profile = r.hardware_profile;
                s.runtime_configuration = r.runtime_configuration;
            } else if (s.implementation_version != r.algorithm_version ||
                       s.source_revision != r.source_revision ||
                       s.hardware_profile != r.hardware_profile ||
                       s.runtime_configuration != r.runtime_configuration) {
                s.observed_signals.push_back(
                    "Evidence mixes implementation, source revision, hardware or runtime configurations; split cohorts before causal comparison.");
            }
            ++s.total_runs;
            s.experiment_ids.push_back(r.experiment_id);
            if (!r.evidence_reference.empty())
                s.evidence_references.push_back(r.evidence_reference);
            if (!r.lesson.empty() &&
                std::find(s.observed_lessons.begin(), s.observed_lessons.end(), r.lesson) ==
                    s.observed_lessons.end())
                s.observed_lessons.push_back(r.lesson);

            if (r.outcome == creative::ExperimentOutcome::Succeeded) ++s.successes;
            else if (r.outcome == creative::ExperimentOutcome::Partial) ++s.partials;
            else if (r.outcome == creative::ExperimentOutcome::Failed) ++s.failures;
            else if (r.outcome == creative::ExperimentOutcome::Cancelled) ++s.cancelled;

            if (r.outcome != creative::ExperimentOutcome::Cancelled) {
                elapsed += static_cast<double>(r.elapsed_milliseconds);
                memory += static_cast<double>(r.peak_memory_bytes);
            }
            if (r.outcome == creative::ExperimentOutcome::Succeeded ||
                r.outcome == creative::ExperimentOutcome::Partial) {
                visual += r.quality.visual_quality;
                structural += r.quality.structural_quality;
                functional += r.quality.functional_quality;
                performance += r.quality.performance_score;
                resource += r.quality.resource_efficiency;
                ++measured_quality;
            }
        }
        if (s.total_runs == 0) return {};
        const auto completed = s.successes + s.partials + s.failures;
        s.failure_rate = completed == 0 ? 0.0 :
            static_cast<double>(s.failures) / static_cast<double>(completed);
        const auto timed = completed;
        if (timed != 0) {
            s.mean_elapsed_ms = elapsed / static_cast<double>(timed);
            s.mean_peak_memory_bytes = memory / static_cast<double>(timed);
        }
        if (measured_quality != 0) {
            const double n = static_cast<double>(measured_quality);
            s.mean_visual_quality = visual / n;
            s.mean_structural_quality = structural / n;
            s.mean_functional_quality = functional / n;
            s.mean_performance_score = performance / n;
            s.mean_resource_efficiency = resource / n;
        }
        if (s.failures != 0)
            s.observed_signals.push_back("Observed failed-run count: " + std::to_string(s.failures) + ".");
        if (s.partials != 0)
            s.observed_signals.push_back("Observed partial-run count: " + std::to_string(s.partials) + ".");
        if (s.cancelled != 0)
            s.observed_signals.push_back("Observed cancelled-run count: " + std::to_string(s.cancelled) + "; excluded from failure-rate denominator.");
        if (measured_quality != 0) {
            if (s.mean_visual_quality < 0.5)
                s.observed_signals.push_back("Measured visual-quality mean is below 0.5.");
            if (s.mean_structural_quality < 0.5)
                s.observed_signals.push_back("Measured structural-quality mean is below 0.5.");
            if (s.mean_functional_quality < 0.5)
                s.observed_signals.push_back("Measured functional-quality mean is below 0.5.");
            if (s.mean_performance_score < 0.5)
                s.observed_signals.push_back("Measured performance-score mean is below 0.5.");
            if (s.mean_resource_efficiency < 0.5)
                s.observed_signals.push_back("Measured resource-efficiency mean is below 0.5.");
        }
        return {std::move(s)};
    }
};

inline bool map_failure_studio(const std::string& scope, StudioDomain& out) {
    if (scope == "Shared") out = StudioDomain::Shared;
    else if (scope == "Game") out = StudioDomain::Game;
    else if (scope == "Asset3D") out = StudioDomain::Asset3D;
    else if (scope == "Animation") out = StudioDomain::Animation;
    else if (scope == "Movie") out = StudioDomain::Movie;
    else if (scope == "Simulation") out = StudioDomain::Simulation;
    else return false;
    return true;
}

struct FailureLessonPersistenceResult {
    std::size_t stored = 0;
    bool persisted = false;
    std::string reason;
};

inline FailureLessonPersistenceResult persist_failure_lessons(
    const std::vector<FailureLearningSummary>& summaries,
    const std::string& studio_scope,
    EnhancedEpisodicMemoryStore& store,
    const std::filesystem::path& path,
    std::uint64_t tick) {

    FailureLessonPersistenceResult result;
    StudioDomain studio = StudioDomain::Shared;
    if (!map_failure_studio(studio_scope, studio)) {
        result.reason = "Unknown studio scope; refusing to store failure lessons.";
        return result;
    }
    std::vector<AlgorithmLearningRecord> batch;
    for (const auto& s : summaries) {
        if (s.total_runs == 0 || s.total_runs != s.experiment_ids.size() ||
            s.cancelled >= s.total_runs || s.failures > s.total_runs - s.cancelled ||
            s.partials > s.total_runs - s.cancelled - s.failures ||
            s.successes != s.total_runs - s.cancelled - s.failures - s.partials ||
            s.algorithm_id.empty() ||
            s.task_fingerprint.empty() || s.benchmark_version.empty()) {
            result.reason = "Failure summary is missing identity or experiment evidence.";
            return result;
        }
        AlgorithmLearningRecord record;
        // Separate experiment cohorts must survive subsequent learning rounds.
        std::ostringstream identity;
        identity << std::quoted(studio_scope) << std::quoted(s.algorithm_id)
                 << std::quoted(s.task_fingerprint) << std::quoted(s.benchmark_version);
        for (const auto& id : s.experiment_ids) identity << std::quoted(id);
        record.id = "failure:" + learning_detail::hex64(learning_detail::fnv1a64(identity.str()));
        record.studio = studio;
        record.algorithm_id = s.algorithm_id;
        record.profile_name = s.task_fingerprint;
        record.parameters_summary = "benchmark=" + s.benchmark_version +
            "; implementation=" + s.implementation_version +
            "; source_revision=" + s.source_revision +
            "; hardware=" + s.hardware_profile +
            "; runtime=" + s.runtime_configuration;
        record.outcome = (s.failures != 0) ? LearningOutcome::Failed :
            (s.partials != 0 ? LearningOutcome::Partial : LearningOutcome::Succeeded);
        record.verified = false;
        record.quality_score = 0.0;
        record.tick = tick;
        record.tags = {"failure-learning", "observed-experiment-evidence"};
        record.why_explanation = "Observed experiment summary; root cause is not inferred. "
            "runs=" + std::to_string(s.total_runs) +
            "; successes=" + std::to_string(s.successes) +
            "; partials=" + std::to_string(s.partials) +
            "; failures=" + std::to_string(s.failures) +
            "; cancelled=" + std::to_string(s.cancelled) +
            "; failure_rate=" + std::to_string(s.failure_rate) +
            "; mean_elapsed_ms=" + std::to_string(s.mean_elapsed_ms) +
            "; mean_peak_memory_bytes=" + std::to_string(s.mean_peak_memory_bytes);
        for (const auto& signal : s.observed_signals)
            record.why_explanation += "\nObserved: " + signal;
        for (const auto& lesson : s.observed_lessons)
            record.why_explanation += "\nExperiment lesson: " + lesson;
        record.provenance = "experiment_ids=";
        for (const auto& id : s.experiment_ids) record.provenance += id + ",";
        record.provenance += "; evidence_references=";
        for (const auto& ref : s.evidence_references) record.provenance += ref + ",";
        record.licence = "Experiment evidence licence/provenance is inherited from each referenced source; verify before redistributing implementation code.";
        if (record.why_explanation.size() > 65536 ||
            record.provenance.size() > 65536 || record.parameters_summary.size() > 65536) {
            result.reason = "Failure lesson exceeds durable learning-store field limits.";
            return result;
        }
        batch.push_back(std::move(record));
    }
    if (!store.record_and_save(std::move(batch), path, result.stored)) {
        result.reason = "Learning batch rejected or durable write failed. No changes committed.";
        return result;
    }
    result.persisted = true;
    result.reason = "Observed failure and partial-outcome lessons saved; no unverified root cause or replacement is asserted.";
    return result;
}

} // namespace mtb::ai::v2::research
