#include "../../Source/Core/local_llm_provider.hpp"
#include "../../Source/Core/intelligence/local_research.hpp"
#include "../../Source/Core/intelligence/ai_research_algorithm_evaluation.hpp"
#include "../../Source/Core/intelligence/ai_research_learning_bridge.hpp"
#include "../../Source/Core/intelligence/ai_research_failure_learning.hpp"
#include <iostream>

namespace ai = mtb::ai;
namespace v2 = mtb::ai::v2;
namespace research = mtb::ai::v2::research;
namespace fs = std::filesystem;

static int write_evidence(const fs::path& path) {
    v2::EnhancedEpisodicMemoryStore store;
    research::ResearchSourceContext source;
    source.source_url = "https://example.org/mesh";
    source.source_title = "Mesh sampling";
    source.source_publisher = "Example";
    source.source_version = "1";
    source.retrieved_utc = "2026-12-24T00:00:00Z";
    source.provider = "local";
    source.model_revision = "fixture";
    source.source_content_sha256 = std::string(64, 'a');
    auto report = research::ResearchKnowledgeExtractor{}.extract(
        "Use $mesh_weight / samples$ for this trial.", source);
    if (report.candidates.size() != 1) return 1;
    research::ResearchQuarantine quarantine;
    ai::LocalAiRuntime runtime;
    ai::LocalLlmConfig config;
    config.device_provider = ai::Provider::LocalCpu;
    config.enabled = true;
    unsigned calls = 0;
    ai::LocalLlmProvider model(config, [&](const ai::LocalHttpRequest& request) {
        ++calls;
        if (request.body.find("Reference excerpts") != std::string::npos)
            return ai::LocalHttpResponse{400,{}};
        return ai::LocalHttpResponse{200,
            R"({"choices":[{"message":{"content":"Use $mesh_weight / samples$ for this trial."}}]})"};
    });
    if (!runtime.register_provider(&model)) return 34;
    mtb::sim_make::AiPolicy policy;
    mtb::sim_make::ResearchSource registered{source.source_url, source.source_version, source.source_title};
    ai::AiTaskRequest query;
    query.prompt = "Extract the mesh sampling formula from this excerpt: mesh_weight / samples";
    query.allow_remote = true;
    query.learn_on_success = true;
    query.learn_entry_id = "unreviewed";
    const auto acquire = [&] {
        return ai::query_local_research(runtime, policy, query, registered,
            source.retrieved_utc, quarantine, false);
    };
    if (acquire().response.ok || !policy.configure(mtb::sim_make::AiProvider::Local,true,false) ||
        acquire().response.ok || !policy.set_research_enabled(true) ||
        acquire().response.ok || calls || !policy.record_source(registered)) return 35;
    query.domain = "unknown-studio";
    if (acquire().response.ok || calls) return 38;
    query.domain.clear();
    const auto capture = acquire();
    if (capture.captured_ids.size()!=1 || calls!=1 || !capture.response.ok ||
        runtime.knowledge().find(query.learn_entry_id) || runtime.memory().size()) return 36;
    const auto item = *quarantine.find(capture.captured_ids.front());
    if (item.state!=research::ReviewState::Captured || item.provider!="local" ||
        item.model_revision!=capture.response.provenance || item.body!="mesh_weight / samples" ||
        !item.source_content_sha256.empty() || !item.licence_spdx.empty()) return 37;
    if (acquire().duplicates!=1 || quarantine.size()!=1 || !quarantine.mark_parsed(item.id)) return 2;
    if (research::promote_approved_research(quarantine, item.id, store, path, 1).persisted)
        return 3;
    using Authority = research::VerificationAuthority;
    if (!quarantine.verify_provenance(item.id, Authority::TrustedResolver, source.source_content_sha256) ||
        !quarantine.verify_licence(item.id, Authority::TrustedResolver, "MIT",
            "https://example.org/licence", std::string(64,'b')) ||
        !quarantine.approve_for_knowledge(item.id, Authority::HumanReviewer, "Reviewed mesh paper."))
        return 4;
    if (!research::promote_approved_research(quarantine, item.id, store, path, 2).persisted)
        return 5;

    ai::creative::CreativeExperimentLedger ledger;
    research::BenchmarkRunEvidence run;
    run.experiment_id = "mesh-trial-42";
    run.algorithm_id = "mesh-decimator";
    run.algorithm_version = "1";
    run.benchmark_version = "bench-v1";
    run.implementation_source_revision = "rev-42";
    run.hardware_profile = "AMD-gfx1150";
    run.runtime_configuration = "vulkan";
    run.task_fingerprint = "mesh-sampling";
    run.input_fingerprint = "fixture-a";
    run.toolchain_fingerprint = "fixture-compiler";
    run.measurement_protocol = "one-pass";
    run.output_hash = "partial-output";
    run.outcome = ai::creative::ExperimentOutcome::Failed;
    run.failure_lesson = "Degenerate triangles at the mesh boundary.";
    if (!research::record_benchmark_evidence(report.candidates.front(), run, ledger).accepted)
        return 6;
    const auto lessons = research::FailureLearningAnalyzer{}.analyze(ledger, run.algorithm_id,
        run.task_fingerprint, run.benchmark_version);
    auto result = research::persist_failure_lessons(lessons, "Game", store, path, 3);
    if (!result.persisted || result.stored != 1) return 7;

    for (const auto studio : {v2::StudioDomain::Game, v2::StudioDomain::Asset3D,
             v2::StudioDomain::Animation, v2::StudioDomain::Movie, v2::StudioDomain::Simulation}) {
        v2::AlgorithmLearningRecord r;
        r.id = "sample-" + std::to_string(static_cast<unsigned>(studio));
        r.studio = studio;
        r.algorithm_id = "mesh-simplification";
        r.profile_name = "fixture-" + r.id;
        r.why_explanation = "Measured on the specified device.";
        r.provenance = "test:" + r.id;
        r.licence = "MIT";
        r.outcome = v2::LearningOutcome::Succeeded;
        r.metric_name = "elapsed_ms";
        r.metric_value = 12.5;
        r.hardware_backend = "Vulkan";
        r.hardware_vendor = "AMD";
        r.hardware_architecture = "gfx1150";
        r.hardware_memory_bytes = 4096;
        r.benchmark_evidence = v2::BenchmarkEvidenceKind::Measured;
        r.verified = true;
        if (!store.record(r)) return 8;
    }
    v2::EnhancedKnowledgeBase knowledge;
    if (!knowledge.upsert({"manual:shared","shared","Retopology rules",
            "Keep open boundaries intact.",{},"shared-handbook",true,95,100}) ||
        !knowledge.upsert({"manual:game","game","Retopology limits",
            "Check polygon count.",{},"game-handbook",true,94,101}) ||
        !knowledge.upsert({"manual:movie","movie","Retopology draft",
            "Test seams.",{},"movie-draft",false,30,103})) return 28;
    auto refs = path;
    refs += ".references";
    if (!knowledge.save_to_file(refs) || !knowledge.save_to_file(refs)) return 29;
    // Leave a complete backup for a second process to recover.
    return store.save_to_file(path) && store.save_to_file(path) ? 0 : 9;
}

static int read_evidence(const fs::path& path) {
    ai::LocalAiRuntime runtime;
    auto refs = path;
    refs += ".references";
    if (!runtime.learning().load(path, refs)) return 10;
    ai::LocalLlmConfig config;
    config.enabled = true;
    config.device_provider = ai::Provider::LocalCpu;
    std::string body;
    ai::LocalLlmProvider provider(config, [&](const ai::LocalHttpRequest& request) {
        body = request.body;
        return ai::LocalHttpResponse{200, R"({"choices":[{"message":{"content":"ok"}}]})"};
    });
    if (!runtime.register_provider(&provider)) return 11;
    ai::AiTaskRequest request;
    request.prompt = "mesh";
    const auto contains = [&](const std::string& s) { return body.find(s) != std::string::npos; };
    unsigned index = 0;
    for (const auto* domain : {"game","asset3d","animation","movie","simulation"}) {
        request.domain = domain;
        ++index;
        const auto answer = runtime.execute(request);
        if (!answer.ok || answer.used_offline_fallback || answer.used_remote ||
            answer.local_evidence_ids.size() != (index == 1 ? 3u : 2u)) return 12;
        if (!contains("mesh_weight / samples") || !contains("https://example.org/mesh") ||
            !contains("SPDX=MIT") || !contains("UNVERIFIED") || !contains("partial") ||
            !contains("gfx1150") || !contains("measured") || !contains("elapsed_ms")) return 13;
        if (contains("Degenerate triangles") != (index == 1) ||
            contains("mesh-trial-42") != (index == 1) ||
            contains("failure lesson\\\"") != (index == 1)) return 14;
        for (unsigned i = 1; i <= 5; ++i)
            if (contains("fixture-sample-" + std::to_string(i)) != (index == i)) return 15;
        if (index == 1) std::cout << body << '\n';
    }
    runtime.learning().set_hardware_target(v2::HardwareBenchmarkTarget{"AMD","gfx1100","","",0});
    if (!runtime.execute(request).local_evidence_ids.empty() || contains("gfx1150")) return 16;
    runtime.learning().set_hardware_target(v2::HardwareBenchmarkTarget{"AMD","gfx1150","","",4096});
    if (runtime.execute(request).local_evidence_ids.size()!=1 || !contains("gfx1150")) return 17;
    runtime.learning().set_hardware_target(std::nullopt);
    request.domain = "game";
    if (!runtime.knowledge().upsert({"legacy:mesh","game","Mesh processing",
            "Lower priority note.",{"mesh"},"legacy-mesh-fixture",false,0})) return 39;
    request.max_context_hits = 1;
    const auto bounded = runtime.execute(request);
    if (bounded.local_evidence_ids.size()!=1 || !contains("Degenerate triangles") ||
        !bounded.context_hits.empty() || contains("legacy-mesh-fixture") ||
        bounded.confidence!=0.0 || runtime.knowledge().find("legacy:mesh")->use_count!=0) return 18;
    request.max_context_hits = 0;
    if (!runtime.execute(request).local_evidence_ids.empty() || contains("Reference excerpts")) return 19;
    request.max_context_hits = 3;
    request.prompt = "the ?!";
    if (!runtime.execute(request).local_evidence_ids.empty()) return 20;
    request.prompt = "mesh";
    if (runtime.learning().load(path.string()+".missing") ||
        runtime.execute(request).local_evidence_ids.size()!=3) return 21;
    if (runtime.learning().load(path, refs.string()+".missing")) return 30;
    request.prompt = "retopology";
    if (runtime.execute(request).local_evidence_ids.size()!=2 ||
        !contains("shared-handbook") || !contains("game-handbook") || contains("movie-draft"))
        return 31;
    request.domain = "movie";
    if (runtime.execute(request).local_evidence_ids.size()!=2 || contains("game-handbook") ||
        !contains("movie-draft") || !contains("UNVERIFIED")) return 32;
    request.domain = "game";
    request.prompt = "mesh retopology";
    if (runtime.execute(request).local_evidence_ids.size()!=3 ||
        !contains("mesh-trial-42") || !contains("handbook")) return 33;
    runtime.learning().attach(nullptr);
    if (!runtime.execute(request).local_evidence_ids.empty() || contains("mesh-trial-42")) return 22;
    auto attached = std::make_shared<v2::EnhancedEpisodicMemoryStore>();
    runtime.learning().attach(attached);
    v2::AlgorithmLearningRecord settings;
    settings.id = "preferences";
    settings.algorithm_id = "settings";
    settings.provenance = "settings-manual";
    settings.licence = "MIT";
    request.prompt = "settings";
    if (!attached->record(settings) || runtime.execute(request).local_evidence_ids.size()!=1 ||
        !contains("settings-manual")) return 27;
    return 0;
}

int main(int argc,char** argv) {
    if (argc != 3) return 23;
    const fs::path path(argv[2]);
    if (std::string(argv[1]) == "write") return write_evidence(path);
    if (std::string(argv[1]) == "read") return read_evidence(path);
    if (std::string(argv[1]) == "recover") {
        std::ofstream(path, std::ios::binary | std::ios::trunc) << "truncated";
        std::ofstream(path.string()+".references", std::ios::binary | std::ios::trunc) << "truncated";
        v2::EnhancedEpisodicMemoryStore direct;
        if (direct.load_from_file(path)) return 25;
        const int status = read_evidence(path);
        if (status) return status;
        std::ofstream(path.string()+".bak", std::ios::binary | std::ios::trunc) << "truncated";
        ai::LocalAiRuntime runtime;
        if (runtime.learning().load(path)) return 26;
        return 0;
    }
    return 24;
}
