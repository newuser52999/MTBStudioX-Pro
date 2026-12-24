#include "../Source/Core/mtb_ai_creative_experiment_ledger.hpp"

static mtb::ai::creative::ExperimentRecord sample(
    const char* id, const char* algorithm, double score,
    mtb::ai::creative::ExperimentOutcome outcome =
        mtb::ai::creative::ExperimentOutcome::Succeeded) {
    using namespace mtb::ai::creative;
    ExperimentRecord r;
    r.experiment_id = id;
    r.task_fingerprint = "character-humanoid-v2";
    r.algorithm_id = algorithm;
    r.algorithm_version = "1.0";
    r.benchmark_version = "quality-suite-2";
    r.source_revision = "rev-creative";
    r.output_hash = "sha256:output";
    r.evidence_reference = "artifact://experiment";
    r.lesson = outcome == ExperimentOutcome::Failed ? "Topology collapse at high density." : "Stable fixture result.";
    r.outcome = outcome;
    r.quality = {score, score, score, score, score};
    r.elapsed_milliseconds = 100;
    r.peak_memory_bytes = 1024;
    return r;
}

int main() {
    using namespace mtb::ai::creative;
    CreativeExperimentLedger ledger;
    for (int i = 0; i < 6; ++i) {
        auto candidate = sample(("candidate-" + std::to_string(i)).c_str(), "candidate", 0.90);
        auto baseline = sample(("baseline-" + std::to_string(i)).c_str(), "baseline", 0.80);
        if (!ledger.add(candidate) || !ledger.add(baseline)) return 1;
    }
    auto failed = sample("candidate-fail", "candidate", 0.1, ExperimentOutcome::Failed);
    if (!ledger.add(failed)) return 2;
    auto partial = sample("candidate-partial", "candidate", 0.1, ExperimentOutcome::Partial);
    if (!ledger.add(partial)) return 3;

    const auto assessment = ledger.assess("candidate", "character-humanoid-v2", "quality-suite-2");
    if (assessment.samples != 8 || assessment.successes != 6 ||
        assessment.failures != 1 || assessment.partials != 1 ||
        assessment.lessons.empty()) return 4;

    const auto comparison = ledger.compare("candidate", "baseline",
        "character-humanoid-v2", "quality-suite-2");
    if (!comparison.comparable || comparison.difference < 0.09 ||
        comparison.candidate_samples != 6 || comparison.baseline_samples != 6) return 5;

    ExperimentPolicy policy;
    policy.minimum_samples = 5;
    policy.minimum_improvement = 0.05;
    policy.maximum_failure_rate = 0.20;
    policy.maximum_score_variance = 0.01;
    std::string reason;
    if (!ledger.eligible_for_review("candidate", "baseline",
        "character-humanoid-v2", "quality-suite-2", policy, &reason)) return 6;

    if (ledger.compare("candidate", "baseline", "other-task", "quality-suite-2").comparable) return 7;
    if (ledger.compare("candidate", "baseline", "character-humanoid-v2", "other-suite").comparable) return 8;

    auto duplicate = sample("candidate-0", "candidate", 0.9);
    if (ledger.add(duplicate)) return 9;
    auto invalid = sample("bad-quality", "candidate", 1.5);
    if (ledger.add(invalid)) return 10;
    invalid = sample("bad-outcome", "candidate", 0.9);
    invalid.outcome = static_cast<ExperimentOutcome>(99);
    if (ledger.add(invalid)) return 11;

    CreativeExperimentLedger insufficient;
    if (!insufficient.add(sample("one-candidate", "candidate", 0.99))) return 12;
    if (!insufficient.add(sample("one-baseline", "baseline", 0.50))) return 13;
    if (insufficient.eligible_for_review("candidate", "baseline",
        "character-humanoid-v2", "quality-suite-2", policy, &reason)) return 14;

    CreativeExperimentLedger noisy;
    for (int i = 0; i < 6; ++i) {
        const double value = i % 2 ? 0.99 : 0.51;
        if (!noisy.add(sample(("noisy-" + std::to_string(i)).c_str(), "candidate", value))) return 15;
        if (!noisy.add(sample(("steady-" + std::to_string(i)).c_str(), "baseline", 0.60))) return 16;
    }
    policy.maximum_score_variance = 0.001;
    if (noisy.eligible_for_review("candidate", "baseline",
        "character-humanoid-v2", "quality-suite-2", policy, &reason)) return 17;
    return 0;
}
