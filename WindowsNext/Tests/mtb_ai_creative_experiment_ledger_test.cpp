#include "../Source/Core/mtb_ai_creative_experiment_ledger.hpp"
#include <limits>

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
    r.hardware_profile = "test-reference-hardware";
    r.runtime_configuration = "CPU-Deterministic";
    r.input_fingerprint = "sha256:fixed-character-fixture";
    r.random_seed = 0x4d544258u;
    r.toolchain_fingerprint = "MSVC-19.4-CXX17-W4";
    r.measurement_protocol = "warmup-3-measure-10-median-v1";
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
    auto cancelled = sample("candidate-cancelled", "candidate", 0.1, ExperimentOutcome::Cancelled);
    if (!ledger.add(cancelled)) return 18;

    const auto assessment = ledger.assess("candidate", "character-humanoid-v2", "quality-suite-2");
    if (assessment.samples != 9 || assessment.successes != 6 ||
        assessment.failures != 1 || assessment.partials != 1 || assessment.cancelled != 1 ||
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

    // Invalid policy values must never make eligibility checks permissive.
    auto invalid_policy = policy;
    invalid_policy.minimum_samples = 0;
    if (ledger.eligible_for_review("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2", invalid_policy, &reason) || reason.empty()) return 19;
    invalid_policy = policy;
    invalid_policy.minimum_improvement = std::numeric_limits<double>::quiet_NaN();
    if (ledger.eligible_for_review("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2", invalid_policy, &reason)) return 20;
    invalid_policy = policy;
    invalid_policy.maximum_failure_rate = std::numeric_limits<double>::infinity();
    if (ledger.eligible_for_review("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2", invalid_policy, &reason)) return 21;
    invalid_policy = policy;
    invalid_policy.maximum_score_variance = -0.01;
    if (ledger.eligible_for_review("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2", invalid_policy, &reason)) return 22;

    // A cancelled run must not dilute the completed-run failure rate.
    auto strict_failure_policy = policy;
    strict_failure_policy.maximum_failure_rate = 0.12;
    if (ledger.eligible_for_review("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2", strict_failure_policy, &reason)) return 23;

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

    // A positive average improvement is not enough when its uncertainty is
    // large: the lower 95% confidence bound must clear the policy threshold.
    CreativeExperimentLedger uncertain_improvement;
    for (int i = 0; i < 6; ++i) {
        const double candidate_score = i % 2 ? 0.99 : 0.71;
        if (!uncertain_improvement.add(sample(("uncertain-c-" + std::to_string(i)).c_str(),
            "candidate", candidate_score))) return 49;
        if (!uncertain_improvement.add(sample(("uncertain-b-" + std::to_string(i)).c_str(),
            "baseline", 0.70))) return 50;
    }
    const auto uncertain_comparison = uncertain_improvement.compare("candidate", "baseline",
        "character-humanoid-v2", "quality-suite-2");
    if (!uncertain_comparison.comparable ||
        uncertain_comparison.standard_error <= 0.0 ||
        uncertain_comparison.lower_confidence_bound_95 >= uncertain_comparison.difference) return 51;
    policy.maximum_score_variance = 0.25;
    policy.minimum_improvement = 0.05;
    if (uncertain_improvement.eligible_for_review("candidate", "baseline",
        "character-humanoid-v2", "quality-suite-2", policy, &reason) ||
        reason.find("confidence bound") == std::string::npos) return 52;

    // Identical deterministic results have zero estimated variance and retain
    // the expected improvement lower bound.
    if (comparison.standard_error != 0.0 ||
        comparison.lower_confidence_bound_95 != comparison.difference) return 53;

    // Evidence from different code versions/revisions must not be pooled.
    CreativeExperimentLedger mixed_revision;
    for (int i = 0; i < 6; ++i) {
        auto candidate_version = sample(("candidate-version-" + std::to_string(i)).c_str(),
            "candidate", 0.95);
        auto baseline_version = sample(("baseline-version-" + std::to_string(i)).c_str(),
            "baseline", 0.70);
        if (i == 5) candidate_version.source_revision = "rev-different";
        if (!mixed_revision.add(candidate_version) || !mixed_revision.add(baseline_version)) return 24;
    }
    const auto mixed_assessment = mixed_revision.assess("candidate",
        "character-humanoid-v2", "quality-suite-2");
    if (!mixed_assessment.mixed_implementation ||
        mixed_assessment.warnings.empty()) return 25;
    if (mixed_revision.compare("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2").comparable) return 26;
    if (mixed_revision.eligible_for_review("candidate", "baseline",
        "character-humanoid-v2", "quality-suite-2", policy, &reason)) return 27;

    CreativeExperimentLedger mixed_version;
    for (int i = 0; i < 6; ++i) {
        auto candidate_version = sample(("candidate-algorithm-version-" + std::to_string(i)).c_str(),
            "candidate", 0.95);
        auto baseline_version = sample(("baseline-algorithm-version-" + std::to_string(i)).c_str(),
            "baseline", 0.70);
        if (i == 5) candidate_version.algorithm_version = "2.0";
        if (!mixed_version.add(candidate_version) || !mixed_version.add(baseline_version)) return 28;
    }
    if (mixed_version.compare("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2").comparable) return 29;

    // Benchmark samples from different hardware/runtime configurations are
    // not comparable even when the task and benchmark suite labels match.
    CreativeExperimentLedger mixed_hardware;
    for (int i = 0; i < 6; ++i) {
        auto candidate_hardware = sample(("candidate-hardware-" + std::to_string(i)).c_str(),
            "candidate", 0.95);
        auto baseline_hardware = sample(("baseline-hardware-" + std::to_string(i)).c_str(),
            "baseline", 0.70);
        if (i == 5) candidate_hardware.hardware_profile = "AMD-Radeon-890M-32GB-UMA";
        if (i == 4) candidate_hardware.runtime_configuration = "HIP-Wave32";
        if (!mixed_hardware.add(candidate_hardware) || !mixed_hardware.add(baseline_hardware)) return 30;
    }
    const auto hardware_assessment = mixed_hardware.assess("candidate",
        "character-humanoid-v2", "quality-suite-2");
    if (!hardware_assessment.mixed_hardware_configuration ||
        hardware_assessment.warnings.empty()) return 31;
    if (mixed_hardware.compare("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2").comparable) return 32;
    if (mixed_hardware.eligible_for_review("candidate", "baseline",
        "character-humanoid-v2", "quality-suite-2", policy, &reason)) return 33;

    // Even internally consistent candidate and baseline sets cannot be
    // compared against each other when their hardware/runtime differ.
    CreativeExperimentLedger cross_hardware;
    for (int i = 0; i < 6; ++i) {
        auto candidate_hardware = sample(("candidate-cross-hw-" + std::to_string(i)).c_str(),
            "candidate", 0.95);
        auto baseline_hardware = sample(("baseline-cross-hw-" + std::to_string(i)).c_str(),
            "baseline", 0.70);
        candidate_hardware.hardware_profile = "AMD-Radeon-890M-32GB-UMA";
        baseline_hardware.hardware_profile = "CPU-only-reference";
        candidate_hardware.runtime_configuration = "HIP-Wave32";
        baseline_hardware.runtime_configuration = "CPU-Deterministic";
        if (!cross_hardware.add(candidate_hardware) || !cross_hardware.add(baseline_hardware)) return 36;
    }
    if (cross_hardware.compare("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2").comparable) return 37;

    CreativeExperimentLedger fixed_hardware;
    for (int i = 0; i < 6; ++i) {
        auto candidate_hardware = sample(("candidate-fixed-hardware-" + std::to_string(i)).c_str(),
            "candidate", 0.95);
        auto baseline_hardware = sample(("baseline-fixed-hardware-" + std::to_string(i)).c_str(),
            "baseline", 0.70);
        candidate_hardware.hardware_profile = "AMD-Radeon-890M-32GB-UMA";
        baseline_hardware.hardware_profile = "AMD-Radeon-890M-32GB-UMA";
        candidate_hardware.runtime_configuration = "CPU-Deterministic";
        baseline_hardware.runtime_configuration = "CPU-Deterministic";
        if (!fixed_hardware.add(candidate_hardware) || !fixed_hardware.add(baseline_hardware)) return 34;
    }
    if (!fixed_hardware.compare("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2").comparable) return 35;

    // Inputs, seeds, toolchain and measurement protocol are part of the
    // reproducibility contract and must match between candidate and baseline.
    CreativeExperimentLedger mixed_reproduction;
    for (int i = 0; i < 6; ++i) {
        auto candidate_run = sample(("candidate-repro-" + std::to_string(i)).c_str(),
            "candidate", 0.95);
        auto baseline_run = sample(("baseline-repro-" + std::to_string(i)).c_str(),
            "baseline", 0.70);
        if (i == 5) candidate_run.input_fingerprint = "sha256:different-fixture";
        if (!mixed_reproduction.add(candidate_run) || !mixed_reproduction.add(baseline_run)) return 38;
    }
    const auto repro_assessment = mixed_reproduction.assess("candidate",
        "character-humanoid-v2", "quality-suite-2");
    if (!repro_assessment.mixed_reproduction_contract || repro_assessment.reproducible ||
        repro_assessment.warnings.empty()) return 39;
    if (mixed_reproduction.compare("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2").comparable) return 40;

    CreativeExperimentLedger different_seed;
    for (int i = 0; i < 6; ++i) {
        auto candidate_run = sample(("candidate-seed-" + std::to_string(i)).c_str(),
            "candidate", 0.95);
        auto baseline_run = sample(("baseline-seed-" + std::to_string(i)).c_str(),
            "baseline", 0.70);
        baseline_run.random_seed += 1;
        if (!different_seed.add(candidate_run) || !different_seed.add(baseline_run)) return 41;
    }
    if (different_seed.compare("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2").comparable) return 42;

    CreativeExperimentLedger different_toolchain;
    for (int i = 0; i < 6; ++i) {
        auto candidate_run = sample(("candidate-toolchain-" + std::to_string(i)).c_str(),
            "candidate", 0.95);
        auto baseline_run = sample(("baseline-toolchain-" + std::to_string(i)).c_str(),
            "baseline", 0.70);
        baseline_run.toolchain_fingerprint = "clang-19-CXX17-Wall";
        if (!different_toolchain.add(candidate_run) || !different_toolchain.add(baseline_run)) return 43;
    }
    if (different_toolchain.compare("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2").comparable) return 44;

    CreativeExperimentLedger legacy_metadata;
    for (int i = 0; i < 6; ++i) {
        auto candidate_run = sample(("candidate-legacy-" + std::to_string(i)).c_str(),
            "candidate", 0.95);
        auto baseline_run = sample(("baseline-legacy-" + std::to_string(i)).c_str(),
            "baseline", 0.70);
        candidate_run.input_fingerprint = "unspecified";
        if (!legacy_metadata.add(candidate_run) || !legacy_metadata.add(baseline_run)) return 45;
    }
    if (legacy_metadata.compare("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2").comparable) return 46;

    // An incomplete measurement protocol is independently insufficient,
    // even when input, seed and toolchain metadata otherwise match.
    CreativeExperimentLedger missing_protocol;
    for (int i = 0; i < 6; ++i) {
        auto candidate_run = sample(("candidate-no-protocol-" + std::to_string(i)).c_str(),
            "candidate", 0.95);
        auto baseline_run = sample(("baseline-no-protocol-" + std::to_string(i)).c_str(),
            "baseline", 0.70);
        baseline_run.measurement_protocol = "unspecified";
        if (!missing_protocol.add(candidate_run) || !missing_protocol.add(baseline_run)) return 47;
    }
    if (missing_protocol.compare("candidate", "baseline", "character-humanoid-v2",
        "quality-suite-2").comparable) return 48;
    CreativeExperimentLedger unspecified_device;
    CreativeExperimentLedger many;
    for (int i = 0; i < 32; ++i) {
        auto x = sample(("large-c-" + std::to_string(i)).c_str(), "candidate", i%2 ? 0.9 : 0.7);
        auto y = sample(("large-b-" + std::to_string(i)).c_str(), "baseline", 0.6);
        if (!many.add(x) || !many.add(y)) return 54;
        x.hardware_profile = y.hardware_profile = "unspecified";
        if (!unspecified_device.add(x) || !unspecified_device.add(y)) return 55;
    }
    if (unspecified_device.compare("candidate","baseline","character-humanoid-v2",
        "quality-suite-2").comparable) return 56;
    const auto large = many.compare("candidate","baseline","character-humanoid-v2","quality-suite-2");
    // A 31-degree-of-freedom 95% two-sided critical value exceeds 2.039.
    if (!large.comparable || large.standard_error <= 0.0 ||
        large.lower_confidence_bound_95 > large.difference - 2.039 * large.standard_error) return 57;
    return 0;
}
