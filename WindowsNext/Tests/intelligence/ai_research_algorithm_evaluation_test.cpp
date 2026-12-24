#include "../../Source/Core/intelligence/ai_research_algorithm_evaluation.hpp"

#include "../../Source/Core/local_llm_provider.hpp"
#include <chrono>
#include <iostream>
#include <string>

using namespace mtb::ai::v2::research;

static BenchmarkRunEvidence make_run(const std::string& id,
    const std::string& algorithm, double score, std::uint64_t seed) {
    BenchmarkRunEvidence run;
    run.experiment_id = id;
    run.task_fingerprint = "render:denoise:scene-01";
    run.algorithm_id = algorithm;
    run.algorithm_version = "1.0";
    run.benchmark_version = "denoise-bench-v2";
    run.implementation_source_revision = algorithm == "candidate" ? "abc123" : "def456";
    run.hardware_profile = "AMD-gfx1150-32GiB";
    run.runtime_configuration = "CPU-deterministic";
    run.input_fingerprint = "scene-fingerprint-001";
    run.random_seed = seed;
    run.toolchain_fingerprint = "msvc-2026-cxx20";
    run.measurement_protocol = "warmup-2-measure-5-v1";
    run.output_hash = "output-" + id;
    run.elapsed_milliseconds = algorithm == "candidate" ? 80 : 100;
    run.peak_memory_bytes = 1024u * 1024u;
    run.outcome = mtb::ai::creative::ExperimentOutcome::Succeeded;
    run.quality = {score, score, score, score, score};
    return run;
}

int main() {
    ResearchSourceContext source;
    source.source_url = "https://example.org/denoiser";
    source.source_content_sha256 = std::string(64, 'a');
    ExtractedResearchCandidate candidate;
    candidate.kind = EvidenceKind::Algorithm;
    candidate.title = "Candidate denoising algorithm";
    candidate.body = "Reference description only";
    candidate.fingerprint = "0123456789abcdef";
    candidate.source = source;

    mtb::ai::creative::CreativeExperimentLedger ledger;
    BenchmarkRunEvidence invalid = make_run("invalid", "candidate", 0.9, 7);
    invalid.input_fingerprint.clear();
    if (record_benchmark_evidence(candidate, invalid, ledger).accepted) return 1;

    for (int i = 0; i < 5; ++i) {
        const auto baseline = make_run("base-" + std::to_string(i), "baseline", 0.50, 100u);
        const auto proposed = make_run("cand-" + std::to_string(i), "candidate", 0.80, 100u);
        if (!record_benchmark_evidence(candidate, baseline, ledger).accepted) return 2;
        if (!record_benchmark_evidence(candidate, proposed, ledger).accepted) return 3;
    }

    mtb::ai::creative::ExperimentPolicy policy;
    policy.minimum_samples = 5;
    policy.minimum_improvement = 0.02;
    const auto review = evaluate_against_baseline(ledger, "candidate", "baseline",
        "render:denoise:scene-01", "denoise-bench-v2", policy);
    if (!review.comparison.comparable || !review.eligible_for_review) return 4;
    if (review.comparison.candidate_samples != 5 ||
        review.comparison.baseline_samples != 5) return 5;
    if (review.comparison.lower_confidence_bound_95 < 0.02) return 6;

    const auto path = std::filesystem::temp_directory_path() /
        ("mtb-review-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
         ".mtblearn");
    namespace v2 = mtb::ai::v2;
    v2::EnhancedEpisodicMemoryStore store;
    auto save = [&](const auto& runs, const auto& thresholds) {
        return persist_algorithm_review(runs, "candidate", "baseline", "render:denoise:scene-01",
            "denoise-bench-v2", thresholds, v2::StudioDomain::Movie, store, path, 44);
    };
    auto invalid_policy = policy;
    invalid_policy.minimum_improvement = std::numeric_limits<double>::quiet_NaN();
    if (save(ledger, invalid_policy).persisted || store.size()) return 10;
    const auto approved = save(ledger, policy);
    if (!approved.persisted || !approved.review.eligible_for_review ||
        !save(ledger, policy).persisted || store.size()!=1) return 11;
    auto stricter = policy;
    stricter.minimum_improvement = 0.5;
    const auto below = save(ledger, stricter);
    if (!below.persisted || below.review.eligible_for_review ||
        approved.record_id == below.record_id || store.size()!=2) return 12;
    mtb::ai::LocalAiRuntime runtime;
    if (!runtime.learning().load(path)) return 13;
    std::string body;
    mtb::ai::LocalLlmConfig config;
    config.enabled = true;
    config.device_provider = mtb::ai::Provider::LocalCpu;
    mtb::ai::LocalLlmProvider provider(config,[&](const mtb::ai::LocalHttpRequest& request){
        body = request.body;
        return mtb::ai::LocalHttpResponse{200,R"({"choices":[{"message":{"content":"ok"}}]})"};
    });
    if (!runtime.register_provider(&provider)) return 14;
    mtb::ai::AiTaskRequest request;
    request.prompt = "denoise";
    request.domain = "movie";
    const auto response = runtime.execute(request);
    if (!response.ok || response.local_evidence_ids.size()!=2 ||
        body.find("review_eligible=yes")==std::string::npos ||
        body.find("review_eligible=no")==std::string::npos ||
        body.find("score_difference_lower_bound_95")==std::string::npos ||
        body.find("candidate_run=cand-0")==std::string::npos ||
        body.find("baseline_run=base-0")==std::string::npos ||
        body.find("estimated")==std::string::npos ||
        body.find("UNVERIFIED")==std::string::npos ||
        body.find("AMD-gfx1150-32GiB")==std::string::npos) return 15;
    if (!store.recall("denoise", v2::StudioDomain::Movie, 5, true).empty()) return 16;
    auto mixed_seed = ledger;
    if (!record_benchmark_evidence(candidate, make_run("seed", "candidate", 0.99, 999),
            mixed_seed).accepted ||
        evaluate_against_baseline(mixed_seed, "candidate", "baseline",
            "render:denoise:scene-01", "denoise-bench-v2", policy).comparison.comparable) return 9;

    // Same algorithm/task/benchmark but mismatched inputs must not be pooled.
    auto mismatch = make_run("mismatch", "candidate", 0.99, 100);
    mismatch.input_fingerprint = "different-scene";
    if (!record_benchmark_evidence(candidate, mismatch, ledger).accepted) return 7;
    const auto rejected = evaluate_against_baseline(ledger, "candidate", "baseline",
        "render:denoise:scene-01", "denoise-bench-v2", policy);
    if (rejected.eligible_for_review || rejected.comparison.comparable) return 8;

    if (save(ledger, policy).persisted || store.size()!=2) return 17;
    std::filesystem::remove(path);
    auto backup = path;
    backup += ".bak";
    std::filesystem::remove(backup);
    std::cout << "Research algorithm evaluation bridge tests passed.\n";
    return 0;
}
