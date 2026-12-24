#include "../Source/Core/mtb_ai_incremental_index_manifest.hpp"
#include <algorithm>
#include <string>
#include <vector>

static mtb::ai::architecture::IndexedFileRecord record(
    const char* path, const char* hash, const char* config = "Win64-Debug") {
    mtb::ai::architecture::IndexedFileRecord r;
    r.relative_path = path;
    r.sha256 = hash;
    r.configuration = config;
    r.source_revision = "rev-manifest";
    return r;
}

int main() {
    using namespace mtb::ai::architecture;
    IncrementalIndexManifest manifest("newuser52999/MTBStudioX-Pro", "rev-manifest");
    const auto a = record("src/game.cpp",
        "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa");
    const auto b = record("src/physics.cpp",
        "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb");
    if (!manifest.upsert(a) || !manifest.upsert(b)) return 1;

    const auto changed = record("src/physics.cpp",
        "cccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccccc");
    const auto added = record("src/audio.cpp",
        "dddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddddd");
    const std::vector<IndexedFileRecord> current{a, changed, added};
    ManifestReport report;
    const auto deltas = manifest.compare(current, report);
    if (!report.valid || report.unchanged != 1 || report.changed != 1 ||
        report.added != 1 || report.removed != 0 || deltas.size() != 3) return 2;

    bool saw_unchanged = false, saw_changed = false, saw_added = false;
    for (const auto& d : deltas) {
        saw_unchanged |= d.relative_path == "src/game.cpp" &&
            d.disposition == IndexDisposition::Unchanged;
        saw_changed |= d.relative_path == "src/physics.cpp" &&
            d.disposition == IndexDisposition::Changed;
        saw_added |= d.relative_path == "src/audio.cpp" &&
            d.disposition == IndexDisposition::Added;
    }
    if (!saw_unchanged || !saw_changed || !saw_added) return 3;

    if (!manifest.upsert(changed) || !manifest.upsert(added)) return 4;
    const auto removed_snapshot = std::vector<IndexedFileRecord>{a, changed};
    const auto removed_deltas = manifest.compare(removed_snapshot, report);
    if (!report.valid || report.removed != 1 || removed_deltas.size() != 3) return 5;

    const auto serialized = manifest.serialize();
    IncrementalIndexManifest restored("newuser52999/MTBStudioX-Pro", "rev-manifest");
    std::string error;
    if (!restored.load(serialized, &error) || !error.empty() ||
        restored.records().size() != manifest.records().size()) return 6;
    if (restored.serialize() != serialized) return 7;

    auto tampered = serialized;
    const auto marker = tampered.find("src");
    if (marker != std::string::npos) tampered[marker] = 'x';
    IncrementalIndexManifest rejected("newuser52999/MTBStudioX-Pro", "rev-manifest");
    if (rejected.load(tampered, &error)) return 8;

    IncrementalIndexManifest wrong_revision("another/repository", "rev-other");
    if (wrong_revision.load(serialized, &error)) return 9;

    auto unsafe = record("../escape.cpp",
        "eeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeeee");
    if (manifest.upsert(unsafe)) return 10;
    auto bad_hash = record("src/bad.cpp", "not-a-sha256");
    if (manifest.upsert(bad_hash)) return 11;

    auto duplicate = current;
    duplicate.push_back(current.front());
    const auto invalid = manifest.compare(duplicate, report);
    if (report.valid || !invalid.empty() || report.error.empty()) return 12;

    // A new commit loads the previous manifest, compares hashes, then upserts only changed files.\n    IncrementalIndexManifest next_commit("newuser52999/MTBStudioX-Pro", "rev-next");\n    if (!next_commit.load(serialized, &error)) return 14;\n    auto next_a = a;\n    next_a.source_revision = "rev-next";\n    auto next_changed = changed;\n    next_changed.source_revision = "rev-next";\n    ManifestReport next_report;\n    const auto next_delta = next_commit.compare({next_a, next_changed}, next_report);\n    if (!next_report.valid || next_report.unchanged != 2 || next_report.removed != 1) return 15;\n    if (!next_commit.upsert(next_a) || !next_commit.upsert(next_changed)) return 16;\n\n    auto trailing = serialized + "garbage";
    IncrementalIndexManifest trailing_rejected("newuser52999/MTBStudioX-Pro", "rev-manifest");
    if (trailing_rejected.load(trailing, &error)) return 17;
    return 0;
}
