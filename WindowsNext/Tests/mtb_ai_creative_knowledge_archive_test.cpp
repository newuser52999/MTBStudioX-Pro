#include "../Source/Core/mtb_ai_creative_knowledge_archive.hpp"


static std::string rewrite_first_record_elapsed(const std::string& serialized,
                                                const std::string& elapsed) {
    auto bytes = serialized;
    const auto first = bytes.find('\n');
    const auto second = first == std::string::npos ? first : bytes.find('\n', first + 1);
    const auto end = second == std::string::npos ? second : bytes.find('\n', second + 1);
    if (end == std::string::npos) return {};
    const auto row = bytes.substr(second + 1, end - second - 1);
    std::size_t start = 0;
    for (int field = 0; field < 17; ++field) {
        const auto tab = row.find('\t', start);
        if (tab == std::string::npos) return {};
        start = tab + 1;
    }
    const auto tab = row.find('\t', start);
    if (tab == std::string::npos) return {};
    bytes.replace(second + 1 + start, tab - start, elapsed);
    const auto trailer = bytes.rfind("FNV1A64 ");
    if (trailer == std::string::npos) return {};
    const auto payload = bytes.substr(0, trailer);
    std::uint64_t hash = 14695981039346656037ull;
    for (const unsigned char c : payload) { hash ^= c; hash *= 1099511628211ull; }
    std::ostringstream checksum;
    checksum << "FNV1A64 " << std::hex << std::setw(16) << std::setfill('0') << hash << '\n';
    bytes.replace(trailer, std::string::npos, checksum.str());
    return bytes;
}

static mtb::ai::creative::CreativeKnowledgeRecord make_record(
    const char* id, mtb::ai::creative::ExperimentOutcome outcome, double score) {
    using namespace mtb::ai::creative;
    CreativeKnowledgeRecord r;
    r.experiment_id = id;
    r.studio = Studio::Asset3D;
    r.output = OutputKind::Character;
    r.task_fingerprint = "humanoid-character-v3";
    r.algorithm_id = "procedural-humanoid";
    r.algorithm_version = "2.1";
    r.benchmark_version = "character-quality-v3";
    r.source_revision = "rev-123";
    r.output_hash = "sha256:generated-output";
    r.evidence_reference = "artifact://validation/123";
    r.lesson = outcome == ExperimentOutcome::Failed ?
        "High polygon density caused deformation failure." : "Stable proportions and deformation.";
    r.outcome = outcome;
    r.quality = {score, score, score, score, score};
    r.elapsed_milliseconds = 250;
    r.peak_memory_bytes = 1024 * 1024;
    return r;
}

int main() {
    using namespace mtb::ai::creative;
    CreativeKnowledgeArchive archive("newuser52999/MTBStudioX-Pro");
    if (!archive.upsert(make_record("failed-1", ExperimentOutcome::Failed, 0.1))) return 1;
    if (!archive.upsert(make_record("partial-1", ExperimentOutcome::Partial, 0.6))) return 2;
    if (!archive.upsert(make_record("success-low", ExperimentOutcome::Succeeded, 0.75))) return 3;
    if (!archive.upsert(make_record("success-high", ExperimentOutcome::Succeeded, 0.95))) return 4;
    auto duplicate_success = make_record("success-high", ExperimentOutcome::Failed, 0.01);
    duplicate_success.lesson = "Attempted overwrite must not replace the original success record.";
    if (archive.upsert(duplicate_success)) return 5;
    const auto& immutable_records = archive.records();
    bool original_success_preserved = false;
    for (const auto& record : immutable_records)
        if (record.experiment_id == "success-high")
            original_success_preserved = record.outcome == ExperimentOutcome::Succeeded &&
                record.quality.visual_quality == 0.95 &&
                record.lesson == "Stable proportions and deformation.";
    if (!original_success_preserved) return 22;

    KnowledgeQuery query;
    query.studio = Studio::Asset3D;
    query.output = OutputKind::Character;
    query.task_fingerprint = "humanoid-character-v3";
    query.limit = 3;
    const auto matches = archive.query(query);
    if (matches.size() != 3 || matches[0].experiment_id != "success-high" ||
        matches[1].experiment_id != "success-low" ||
        matches[2].experiment_id != "partial-1") return 6;

    auto wrong_studio = query;
    wrong_studio.studio = Studio::Game;
    if (!archive.query(wrong_studio).empty()) return 7;
    auto wrong_task = query;
    wrong_task.task_fingerprint = "different-task";
    if (!archive.query(wrong_task).empty()) return 8;
    query.limit = 0;
    if (!archive.query(query).empty()) return 9;

    const auto serialized = archive.serialize();
    CreativeKnowledgeArchive restored("newuser52999/MTBStudioX-Pro");
    std::string error;
    if (!restored.load(serialized, &error) || !error.empty()) return 10;
    if (restored.serialize() != serialized || restored.records().size() != 4) return 11;
    // Even a correctly checksummed archive must reject signed/whitespace numeric fields.
    const auto signed_elapsed = rewrite_first_record_elapsed(serialized, "-1");
    CreativeKnowledgeArchive signed_rejected("newuser52999/MTBStudioX-Pro");
    if (signed_elapsed.empty() || signed_rejected.load(signed_elapsed, &error)) return 23;
    const auto spaced_elapsed = rewrite_first_record_elapsed(serialized, " 1");
    CreativeKnowledgeArchive spaced_rejected("newuser52999/MTBStudioX-Pro");
    if (spaced_elapsed.empty() || spaced_rejected.load(spaced_elapsed, &error)) return 24;
    const auto restored_matches = restored.query(KnowledgeQuery{
        Studio::Asset3D, OutputKind::Character, "humanoid-character-v3", 4});
    if (restored_matches.size() != 4 || restored_matches.front().outcome !=
        ExperimentOutcome::Succeeded) return 12;

    auto tampered = serialized;
    const auto lesson = tampered.find("High");
    if (lesson != std::string::npos) tampered[lesson] = 'X';
    CreativeKnowledgeArchive tamper_rejected("newuser52999/MTBStudioX-Pro");
    if (tamper_rejected.load(tampered, &error)) return 13;

    CreativeKnowledgeArchive wrong_repo("another/repository");
    if (wrong_repo.load(serialized, &error)) return 14;
    CreativeKnowledgeArchive trailing_rejected("newuser52999/MTBStudioX-Pro");
    if (trailing_rejected.load(serialized + "extra", &error)) return 15;

    auto invalid = make_record("unsafe", ExperimentOutcome::Succeeded, 0.5);
    invalid.quality.visual_quality = 1.5;
    if (archive.upsert(invalid)) return 16;
    invalid = make_record("bad-enum", ExperimentOutcome::Succeeded, 0.5);
    invalid.output = static_cast<OutputKind>(255);
    if (archive.upsert(invalid)) return 17;
    invalid = make_record("missing-id", ExperimentOutcome::Succeeded, 0.5);
    invalid.experiment_id.clear();
    if (archive.upsert(invalid)) return 18;

    // Bridge a real experiment-ledger record into the archive.\n
    ExperimentRecord ledger_experiment;
    ledger_experiment.experiment_id = "from-ledger";
    ledger_experiment.task_fingerprint = "humanoid-character-v3";
    ledger_experiment.algorithm_id = "ledger-algorithm";
    ledger_experiment.algorithm_version = "1";
    ledger_experiment.benchmark_version = "character-quality-v3";
    ledger_experiment.source_revision = "rev-123";
    ledger_experiment.output_hash = "sha256:ledger-output";
    ledger_experiment.evidence_reference = "artifact://ledger";
    ledger_experiment.lesson = "Imported from experiment ledger.";
    ledger_experiment.outcome = ExperimentOutcome::Succeeded;
    ledger_experiment.quality = {0.8, 0.8, 0.8, 0.8, 0.8};
    ledger_experiment.elapsed_milliseconds = 80;
    ledger_experiment.peak_memory_bytes = 2048;
    if (!archive.import_experiment(ledger_experiment, Studio::Asset3D, OutputKind::Character)) return 20;
    if (archive.records().size() != 5) return 21;
\n    // Failed and partial lessons survive archive round-trip and remain searchable.
    const auto& records = restored.records();
    bool retained_failure_lesson = false;
    for (const auto& r : records)
        retained_failure_lesson |= r.outcome == ExperimentOutcome::Failed &&
            r.lesson.find("deformation failure") != std::string::npos;
    if (!retained_failure_lesson) return 19;
    return 0;
}
