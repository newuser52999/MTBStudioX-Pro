#include "../Source/Core/mtb_ai_creative_knowledge_archive_storage.hpp"
#include <filesystem>
#include <fstream>
#include <string>

static mtb::ai::creative::CreativeKnowledgeRecord record(
    const char* id, const char* lesson) {
    using namespace mtb::ai::creative;
    CreativeKnowledgeRecord r;
    r.experiment_id = id;
    r.studio = Studio::Asset3D;
    r.output = OutputKind::Character;
    r.task_fingerprint = "storage-character-task";
    r.algorithm_id = "character-topology";
    r.algorithm_version = "1";
    r.benchmark_version = "benchmark-1";
    r.source_revision = "rev-storage";
    r.output_hash = "sha256:output";
    r.evidence_reference = "evidence://storage";
    r.lesson = lesson;
    r.outcome = ExperimentOutcome::Succeeded;
    r.quality = {0.9, 0.9, 0.9, 0.8, 0.8};
    r.elapsed_milliseconds = 100;
    r.peak_memory_bytes = 4096;
    return r;
}

static bool write_bytes(const std::filesystem::path& path, const std::string& bytes) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    return static_cast<bool>(out);
}

int main() {
    using namespace mtb::ai::creative;
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / "mtb_creative_archive_storage_test";
    std::error_code ec;
    fs::remove_all(root, ec);
    ec.clear();
    if (!fs::create_directories(root, ec) || ec) return 1;
    const auto primary = root / "creative.archive";

    CreativeKnowledgeArchive first("MTBStudioX-Pro");
    if (!first.upsert(record("episode-1", "First successful lesson."))) return 2;
    archive_storage::SaveResult save_result;
    if (!archive_storage::save(primary, first, &save_result) ||
        !save_result.success || save_result.backup_updated) return 3;

    CreativeKnowledgeArchive second("MTBStudioX-Pro");
    if (!second.upsert(record("episode-1", "First successful lesson.")) ||
        !second.upsert(record("episode-2", "Second successful lesson."))) return 4;
    if (!archive_storage::save(primary, second, &save_result) ||
        !save_result.success || !save_result.backup_updated) return 5;

    // A corrupt current primary must not replace the previously verified backup
    // when a new archive is saved over it.
    if (!write_bytes(primary, "interrupted/corrupt primary")) return 17;
    CreativeKnowledgeArchive third("MTBStudioX-Pro");
    if (!third.upsert(record("episode-1", "First successful lesson.")) ||
        !third.upsert(record("episode-2", "Second successful lesson.")) ||
        !third.upsert(record("episode-3", "Third successful lesson."))) return 18;
    if (!archive_storage::save(primary, third, &save_result) ||
        !save_result.success || save_result.backup_updated) return 19;

    CreativeKnowledgeArchive restored("MTBStudioX-Pro");
    auto loaded = archive_storage::load(primary, restored);
    if (!loaded.success || loaded.source != archive_storage::LoadSource::Primary ||
        restored.records().size() != 3) return 6;

    // A truncated/corrupt primary must recover the prior verified archive.
    if (!write_bytes(primary, "truncated primary")) return 7;
    CreativeKnowledgeArchive recovered("MTBStudioX-Pro");
    loaded = archive_storage::load(primary, recovered);
    if (!loaded.success || !loaded.primary_rejected ||
        loaded.source != archive_storage::LoadSource::Backup ||
        recovered.records().size() != 1 ||
        recovered.records().front().experiment_id != "episode-1" ||
        recovered.records().front().lesson != "First successful lesson.") return 8;

    // A stale temp file is never treated as committed state during load.
    if (!write_bytes(primary, "bad primary") ||
        !write_bytes(root / "creative.archive.tmp", second.serialize())) return 9;
    CreativeKnowledgeArchive stale_temp_check("MTBStudioX-Pro");
    loaded = archive_storage::load(primary, stale_temp_check);
    if (!loaded.success || loaded.source != archive_storage::LoadSource::Backup ||
        stale_temp_check.records().size() != 1) return 10;

    // If both primary and backup are invalid, loading fails without replacing
    // the caller's existing in-memory knowledge.
    if (!write_bytes(root / "creative.archive.bak", "bad backup")) return 11;
    CreativeKnowledgeArchive preserved("MTBStudioX-Pro");
    if (!preserved.upsert(record("memory-preserved", "Do not discard this lesson."))) return 12;
    loaded = archive_storage::load(primary, preserved);
    if (loaded.success || preserved.records().size() != 1 ||
        preserved.records().front().experiment_id != "memory-preserved") return 13;

    // A save into a missing directory must fail without touching the last file.
    const auto missing_parent = root / "missing" / "archive";
    if (archive_storage::save(missing_parent, second, &save_result)) return 14;

    // A first save to a new path creates no artificial backup.
    const auto fresh = root / "fresh.archive";
    if (!archive_storage::save(fresh, first, &save_result) ||
        save_result.backup_updated || !fs::exists(fresh)) return 15;

    fs::remove_all(root, ec);
    return ec ? 16 : 0;
}
