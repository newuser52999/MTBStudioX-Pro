#include "../../Source/Core/intelligence/ai_research_failure_learning.hpp"

#include <filesystem>
#include <iostream>
#include <string>

namespace creative = mtb::ai::creative;
using namespace mtb::ai::v2;
using namespace mtb::ai::v2::research;

int main() {
    creative::CreativeExperimentLedger ledger;
    for (int i = 0; i < 5; ++i) {
        creative::ExperimentRecord r;
        r.experiment_id = "failed-" + std::to_string(i);
        r.task_fingerprint = "asset:mesh-opt:scene-a";
        r.algorithm_id = "candidate-meshlet";
        r.algorithm_version = "0.2";
        r.benchmark_version = "mesh-bench-v1";
        r.source_revision = "deadbeef";
        r.hardware_profile = "AMD-gfx1150-32GiB";
        r.runtime_configuration = "CPU-deterministic";
        r.input_fingerprint = "mesh-input-a";
        r.random_seed = static_cast<std::uint64_t>(i);
        r.toolchain_fingerprint = "msvc-cxx20";
        r.measurement_protocol = "warmup-1-measure-3";
        r.output_hash = "output-" + std::to_string(i);
        r.evidence_reference = "https://example.org/mesh#run=" + std::to_string(i);
        r.lesson = i < 3 ? "Degenerate mesh caused topology validation failure." :
            "Peak memory exceeded the configured budget.";
        r.outcome = i < 3 ? creative::ExperimentOutcome::Failed :
            creative::ExperimentOutcome::Partial;
        r.quality = {0.4, 0.3, 0.7, 0.6, 0.2};
        r.elapsed_milliseconds = 100u + static_cast<std::uint64_t>(i);
        r.peak_memory_bytes = 1024u * 1024u * static_cast<std::uint64_t>(i + 1);
        if (!ledger.add(r)) return 1;
    }

    FailureLearningAnalyzer analyzer;
    const auto summaries = analyzer.analyze(ledger, "candidate-meshlet",
        "asset:mesh-opt:scene-a", "mesh-bench-v1");
    if (summaries.size() != 1) return 2;
    const auto& summary = summaries.front();
    if (summary.total_runs != 5 || summary.failures != 3 ||
        summary.partials != 2 || summary.failure_rate < 0.59 ||
        summary.failure_rate > 0.61) return 3;
    if (summary.observed_lessons.size() != 2 ||
        summary.experiment_ids.size() != 5 ||
        summary.mean_visual_quality < 0.39 ||
        summary.mean_visual_quality > 0.41) return 4;

    const auto empty = analyzer.analyze(ledger, "missing",
        "asset:mesh-opt:scene-a", "mesh-bench-v1");
    if (!empty.empty()) return 5;

    const auto path = std::filesystem::temp_directory_path() /
        "mtb_ai_v2_failure_learning_test.learn";
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
    auto backup = path; backup += ".bak";
    std::filesystem::remove(backup, ignored);

    EnhancedEpisodicMemoryStore store(32);
    const auto saved = persist_failure_lessons(summaries, "Asset3D", store, path, 77);
    if (!saved.persisted || saved.stored != 1) return 6;

    EnhancedEpisodicMemoryStore reloaded(32);
    if (!reloaded.load_from_file_with_backup(path)) return 7;
    const auto recalled = reloaded.recall("candidate-meshlet", StudioDomain::Asset3D,
        8, false, RecallPurpose::AllEvidence);
    if (recalled.size() != 1) return 8;
    if (recalled.front().outcome != LearningOutcome::Failed ||
        recalled.front().verified) return 9;
    if (recalled.front().why_explanation.find("Degenerate mesh") == std::string::npos ||
        recalled.front().why_explanation.find("Peak memory") == std::string::npos) return 10;
    if (recalled.front().provenance.find("failed-0") == std::string::npos) return 11;

    const auto invalid_scope = persist_failure_lessons(summaries, "UnknownStudio",
        reloaded, path, 78);
    if (invalid_scope.persisted) return 12;
    auto cancelled = summary;
    cancelled.failures = cancelled.partials = cancelled.successes = 0;
    cancelled.cancelled = cancelled.total_runs;
    if (persist_failure_lessons({cancelled}, "Game", reloaded, path, 79).persisted)
        return 13;
    auto second = summary;
    second.experiment_ids.front() = "new-trial";
    if (persist_failure_lessons({second, cancelled}, "Asset3D", reloaded, path, 80).persisted ||
        reloaded.size() != 1) return 14;
    auto impossible = path / "child.learn";
    if (persist_failure_lessons({second}, "Asset3D", reloaded, impossible, 81).persisted ||
        reloaded.size() != 1) return 15;
    const auto stored = persist_failure_lessons({second}, "Asset3D", reloaded, path, 82);
    if (!stored.persisted || stored.stored != 1 || reloaded.size() != 2) return 16;
    const auto unchanged = persist_failure_lessons({second}, "Asset3D", reloaded, path, 82);
    if (!unchanged.persisted || unchanged.stored != 0 || reloaded.size() != 2) return 17;
    EnhancedEpisodicMemoryStore tiny(1);
    if (persist_failure_lessons({summary,second}, "Game", tiny, path, 83).persisted ||
        tiny.size() != 0 || !reloaded.load_from_file(path) || reloaded.size() != 2) return 18;

    std::filesystem::remove(path, ignored);
    std::filesystem::remove(backup, ignored);
    std::cout << "Failure learning persistence tests passed.\n";
    return 0;
}
