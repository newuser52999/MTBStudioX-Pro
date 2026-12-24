#include "../../Source/Core/intelligence/ai_algorithm_improvement_planner.hpp"

#include <iostream>
#include <string>

using namespace mtb::ai::v2::research;

int main() {
    FailureLearningSummary failure;
    failure.algorithm_id = "meshlet-builder";
    failure.task_fingerprint = "asset3d:mesh:scene-17";
    failure.benchmark_version = "mesh-bench-v3";
    failure.implementation_version = "1.2";
    failure.source_revision = "a1b2c3";
    failure.hardware_profile = "AMD-gfx1150-32GiB";
    failure.runtime_configuration = "CPU-deterministic";
    failure.total_runs = 8;
    failure.successes = 3;
    failure.partials = 2;
    failure.failures = 3;
    failure.failure_rate = 0.375;
    failure.mean_elapsed_ms = 142.0;
    failure.mean_peak_memory_bytes = 900000000.0;
    failure.mean_visual_quality = 0.8;
    failure.mean_structural_quality = 0.4;
    failure.mean_functional_quality = 0.7;
    failure.mean_performance_score = 0.6;
    failure.mean_resource_efficiency = 0.3;
    failure.observed_lessons = {
        "Degenerate input mesh failed topology validation.",
        "Peak memory exceeded target budget on large mesh."
    };
    failure.observed_signals = {
        "Observed failed-run count: 3.",
        "Measured structural-quality mean is below 0.5."
    };
    failure.experiment_ids = {"exp-01", "exp-02"};
    failure.evidence_references = {"https://example.org/bench#exp-01"};

    ExtractedResearchCandidate research;
    research.kind = EvidenceKind::Algorithm;
    research.title = "Streaming meshlet construction";
    research.body = "Reference algorithm description.";
    research.fingerprint = "0123456789abcdef";
    research.source.source_url = "https://example.org/paper";
    research.source.source_content_sha256 = std::string(64, 'a');

    AlgorithmImprovementPlanner planner;
    const auto plan = planner.propose(failure, {research});
    if (plan.algorithm_id != failure.algorithm_id ||
        plan.task_fingerprint != failure.task_fingerprint) return 1;
    if (plan.plan_id.empty() || plan.steps.empty() ||
        plan.observed_evidence.size() < 2) return 2;
    if (plan.research_references.size() != 2) return 3;
    if (plan.primary_action != ImprovementAction::CompareResearchCandidate) return 4;
    if (plan.production_change_authorized ||
        plan.status != "Proposed; not executed") return 5;
    if (plan.safety_gates.size() < 5) return 6;

    bool has_replay = false, has_memory = false, has_quality = false, has_research = false;
    for (const auto& step : plan.steps) {
        has_replay |= step.objective == "Reproduce observed failures";
        has_memory |= step.objective == "Measure memory pressure";
        has_quality |= step.objective == "Diagnose quality regressions";
        has_research |= step.objective == "Evaluate relevant research candidate";
    }
    if (!has_replay || !has_memory || !has_quality || !has_research) return 7;

    FailureLearningSummary empty;
    const auto invalid = planner.propose(empty);
    if (!invalid.steps.empty() || invalid.production_change_authorized ||
        invalid.safety_gates.empty()) return 8;

    std::cout << "Algorithm improvement planner tests passed.\n";
    return 0;
}
