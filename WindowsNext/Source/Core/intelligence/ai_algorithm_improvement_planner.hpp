#pragma once
// MTBStudioX Pro — evidence-linked algorithm improvement planning.
// Generates reviewable experiment plans, not executable patches or root-cause claims.
#include "ai_research_failure_learning.hpp"
#include "ai_research_knowledge_extractor.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::ai::v2::research {

enum class ImprovementAction : std::uint8_t {
    InvestigateFailure,
    ReduceMemory,
    ImprovePerformance,
    ImproveQuality,
    ImproveRobustness,
    CompareResearchCandidate
};

struct ImprovementExperimentStep {
    std::string objective;
    std::string proposed_change;
    std::string measurement;
    std::string pass_condition;
};

struct AlgorithmImprovementPlan {
    std::string plan_id;
    std::string algorithm_id;
    std::string task_fingerprint;
    std::string benchmark_version;
    std::string source_revision;
    std::string hardware_profile;
    std::string runtime_configuration;
    ImprovementAction primary_action = ImprovementAction::InvestigateFailure;
    std::string hypothesis; // Explicitly unverified; never presented as a discovered cause.
    std::vector<std::string> observed_evidence;
    std::vector<std::string> research_references;
    std::vector<ImprovementExperimentStep> steps;
    std::vector<std::string> safety_gates;
    std::string status = "Proposed; not executed";
    bool production_change_authorized = false;
};

class AlgorithmImprovementPlanner final {
    static constexpr std::size_t kMaxEvidence = 32;
    static constexpr std::size_t kMaxReferences = 32;
    static constexpr std::size_t kMaxSteps = 8;

    static void add_step(AlgorithmImprovementPlan& plan, const std::string& objective,
                         const std::string& change, const std::string& measure,
                         const std::string& pass) {
        if (plan.steps.size() < kMaxSteps)
            plan.steps.push_back({objective, change, measure, pass});
    }

public:
    AlgorithmImprovementPlan propose(
        const FailureLearningSummary& failure,
        const std::vector<ExtractedResearchCandidate>& research = {}) const {

        AlgorithmImprovementPlan plan;
        plan.algorithm_id = failure.algorithm_id;
        plan.task_fingerprint = failure.task_fingerprint;
        plan.benchmark_version = failure.benchmark_version;
        plan.source_revision = failure.source_revision;
        plan.hardware_profile = failure.hardware_profile;
        plan.runtime_configuration = failure.runtime_configuration;
        plan.plan_id = "improve:" + failure.algorithm_id + ":" +
            failure.task_fingerprint + ":" + failure.benchmark_version;

        if (failure.total_runs == 0 || failure.algorithm_id.empty() ||
            failure.task_fingerprint.empty() || failure.benchmark_version.empty()) {
            plan.hypothesis = "Insufficient experiment identity; no improvement hypothesis can be formed.";
            plan.safety_gates.push_back("Reject plan execution until task, algorithm and benchmark identities are complete.");
            return plan;
        }

        plan.hypothesis = "Observed metrics and recorded lessons identify areas to investigate; the causal explanation remains unverified.";
        for (const auto& lesson : failure.observed_lessons) {
            if (plan.observed_evidence.size() >= kMaxEvidence) break;
            if (!lesson.empty() && std::find(plan.observed_evidence.begin(),
                plan.observed_evidence.end(), lesson) == plan.observed_evidence.end())
                plan.observed_evidence.push_back("Recorded experiment lesson: " + lesson);
        }
        for (const auto& signal : failure.observed_signals) {
            if (plan.observed_evidence.size() >= kMaxEvidence) break;
            if (!signal.empty()) plan.observed_evidence.push_back(signal);
        }
        for (const auto& ref : failure.evidence_references) {
            if (plan.research_references.size() >= kMaxReferences) break;
            if (!ref.empty() && std::find(plan.research_references.begin(),
                plan.research_references.end(), ref) == plan.research_references.end())
                plan.research_references.push_back(ref);
        }
        for (const auto& candidate : research) {
            if (plan.research_references.size() >= kMaxReferences) break;
            // Only carry candidates with a source URL and a content identity.
            if (!candidate.source.source_url.empty() && !candidate.fingerprint.empty())
                plan.research_references.push_back(candidate.source.source_url +
                    "#candidate=" + candidate.fingerprint);
        }

        if (failure.failures != 0) {
            plan.primary_action = ImprovementAction::InvestigateFailure;
            add_step(plan, "Reproduce observed failures",
                "Replay the exact failing input, seed, source revision and runtime configuration.",
                "Failure category, output hash and deterministic reproduction rate.",
                "Reproduction is recorded with the same benchmark identity; otherwise stop causal analysis.");
            add_step(plan, "Isolate one variable",
                "Change one bounded implementation parameter or code path in an isolated candidate branch.",
                "Correctness tests and the same benchmark quality vector.",
                "No correctness regression; candidate and baseline remain independently buildable.");
        }
        if (failure.mean_peak_memory_bytes > 0.0) {
            plan.primary_action = failure.mean_peak_memory_bytes > 0.0 &&
                failure.mean_resource_efficiency < 0.5
                ? ImprovementAction::ReduceMemory : plan.primary_action;
            add_step(plan, "Measure memory pressure",
                "Profile allocations, peak resident/UMA use and lifetime; test bounded reuse or streaming only if profiling supports it.",
                "Peak memory bytes, allocation count and output correctness.",
                "Stay within the target hardware budget without reducing correctness or output quality.");
        }
        if (failure.mean_elapsed_ms > 0.0) {
            add_step(plan, "Profile execution bottlenecks",
                "Collect per-stage timings before choosing vectorisation, caching, parallelism or a different algorithm.",
                "Median and tail latency under the fixed measurement protocol.",
                "Improvement exceeds the configured confidence-bound threshold with no quality regression.");
        }
        if (failure.mean_visual_quality < 0.5 ||
            failure.mean_structural_quality < 0.5 ||
            failure.mean_functional_quality < 0.5) {
            plan.primary_action = ImprovementAction::ImproveQuality;
            add_step(plan, "Diagnose quality regressions",
                "Create labelled failure cases and compare intermediate outputs against the baseline.",
                "Visual, structural and functional quality dimensions independently.",
                "No dimension regresses beyond its predeclared tolerance; gains reproduce on held-out inputs.");
        }
        if (!research.empty()) {
            plan.primary_action = ImprovementAction::CompareResearchCandidate;
            add_step(plan, "Evaluate relevant research candidate",
                "Implement the selected reference in an isolated experimental branch after provenance and licence approval.",
                "Same-input candidate-versus-baseline quality, latency, memory and correctness.",
                "Existing experiment policy passes; evidence is hardware-matched and independently reproducible.");
        }
        plan.safety_gates = {
            "Research material is reference-only until provenance, licence and human review gates pass.",
            "Never execute model-generated code in the production process; use isolated build/test execution.",
            "Preserve the current working implementation and its source revision as the rollback baseline.",
            "Use identical input fingerprints, seeds, toolchain, hardware profile and measurement protocol.",
            "Retain failed and partial outcomes with evidence; do not convert hypotheses into verified facts.",
            "Review eligibility is not production promotion; require explicit authorised approval and rollback plan."
        };
        return plan;
    }
};

} // namespace mtb::ai::v2::research
