#include "../Source/Core/mtb_ai_cross_studio_transfer.hpp"

static mtb::ai::creative::CreativeKnowledgeRecord make_record(
    const char* id, mtb::ai::creative::Studio studio,
    mtb::ai::creative::OutputKind output,
    mtb::ai::creative::ExperimentOutcome outcome, const char* task, double score) {
    using namespace mtb::ai::creative;
    CreativeKnowledgeRecord r;
    r.experiment_id = id;
    r.studio = studio;
    r.output = output;
    r.task_fingerprint = task;
    r.algorithm_id = "shared-procedural-method";
    r.algorithm_version = "1.0";
    r.benchmark_version = "benchmark-v1";
    r.source_revision = "rev-transfer";
    r.output_hash = "sha256:output";
    r.evidence_reference = "artifact://evidence";
    r.lesson = outcome == ExperimentOutcome::Failed ?
        "Do not reuse this topology strategy." : "Stable result under tested constraints.";
    r.outcome = outcome;
    r.quality = {score, score, score, score, score};
    return r;
}

int main() {
    using namespace mtb::ai::creative;
    CreativeKnowledgeArchive archive("MTBStudioX-Pro");
    if (!archive.upsert(make_record("asset-character", Studio::Asset3D,
        OutputKind::Character, ExperimentOutcome::Succeeded, "humanoid-v1", 0.95))) return 1;
    if (!archive.upsert(make_record("animation-animal", Studio::Animation,
        OutputKind::Animal, ExperimentOutcome::Partial, "humanoid-v1", 0.80))) return 2;
    if (!archive.upsert(make_record("failed-lesson", Studio::Movie,
        OutputKind::Character, ExperimentOutcome::Failed, "humanoid-v1", 0.90))) return 3;
    if (!archive.upsert(make_record("same-studio", Studio::Game,
        OutputKind::Character, ExperimentOutcome::Succeeded, "humanoid-v1", 0.99))) return 4;
    if (!archive.upsert(make_record("cancelled", Studio::Movie,
        OutputKind::Character, ExperimentOutcome::Cancelled, "humanoid-v1", 0.99))) return 5;
    if (!archive.upsert(make_record("unrelated", Studio::Movie,
        OutputKind::Music, ExperimentOutcome::Succeeded, "humanoid-v1", 0.99))) return 6;

    TransferQuery query;
    query.target_studio = Studio::Game;
    query.target_output = OutputKind::Character;
    query.task_fingerprint = "humanoid-v1";
    query.minimum_score = 0.0;
    std::vector<TransferCandidate> candidates;
    auto report = CrossStudioTransferAdvisor::suggest(archive, query, candidates);
    if (!report.query_valid || report.candidates != 3 || candidates.size() != 3) return 7;
    if (candidates[0].knowledge.experiment_id != "asset-character") return 8;
    bool saw_partial = false, saw_failure = false;
    for (const auto& candidate : candidates) {
        saw_partial |= candidate.knowledge.experiment_id == "animation-animal" &&
            !candidate.caveats.empty();
        saw_failure |= candidate.knowledge.experiment_id == "failed-lesson" &&
            !candidate.caveats.empty();
        if (candidate.knowledge.experiment_id == "failed-lesson" &&
            candidate.caveats.size() < 2) return 9;
    }
    if (!saw_partial || !saw_failure) return 10;

    query.include_partial = false;
    query.include_failed_lessons = false;
    report = CrossStudioTransferAdvisor::suggest(archive, query, candidates);
    if (candidates.size() != 1 || candidates.front().knowledge.experiment_id != "asset-character") return 11;

    query.target_output = OutputKind::Mesh;
    report = CrossStudioTransferAdvisor::suggest(archive, query, candidates);
    if (!candidates.empty()) return 12;

    query.target_output = OutputKind::Character;
    query.target_studio = Studio::Animation;
    query.include_partial = true;
    query.include_failed_lessons = true;
    report = CrossStudioTransferAdvisor::suggest(archive, query, candidates);
    if (candidates.empty()) return 13;
    for (const auto& candidate : candidates)
        if (candidate.knowledge.studio == Studio::Animation) return 14;

    query.limit = 0;
    report = CrossStudioTransferAdvisor::suggest(archive, query, candidates);
    if (report.query_valid || !candidates.empty()) return 15;
    query.limit = 1;
    query.minimum_score = 2.0;
    report = CrossStudioTransferAdvisor::suggest(archive, query, candidates);
    if (report.query_valid) return 16;
    return 0;
}
