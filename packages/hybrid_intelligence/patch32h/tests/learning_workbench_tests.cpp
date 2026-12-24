#include "mtbx/hi/knowledge_quality.hpp"
#include "mtbx/hi/text_import.hpp"

#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>

namespace {
int passed = 0;
int failed = 0;
void check(bool condition, const char* message) {
    if (condition) { ++passed; std::cout << "PASS: " << message << "\n"; }
    else { ++failed; std::cerr << "FAIL: " << message << "\n"; }
}
}

int main() {
    using namespace mtbx::hi::knowledge;
    const auto root = std::filesystem::temp_directory_path() / "mtb_hi_learning_workbench_test";
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root, ec);
    const auto snapshot = (root / "knowledge.mtbhik").string();

    const std::string document =
        "# A Star Pathfinding\n"
        "Algorithm: A* uses f(n)=g(n)+h(n). Use an admissible heuristic for optimal paths.\n"
        "# Failure Lesson\n"
        "The previous heuristic overestimated distance and produced non-optimal routes.\n";

    const auto preview = preview_txt("test-doc-a-star", "test://a-star-notes", document);
    check(preview.status == TextImportStatus::Ok && preview.drafts.size() == 2,
          "TXT import produces two bounded reviewable sections");

    if (preview.drafts.size() == 2) {
        const auto denied = approve_and_store(snapshot, preview.drafts[0], false);
        check(denied.status == IntakeStatus::ApprovalRequired,
              "Knowledge cannot be stored without explicit approval");

        const auto first = approve_and_store(snapshot, preview.drafts[0], true);
        check(first.status == IntakeStatus::Saved && first.total_entries == 1,
              "Explicitly approved algorithm section persists");

        const auto second = approve_and_store(snapshot, preview.drafts[1], true);
        check(second.status == IntakeStatus::Saved && second.total_entries == 2,
              "Failure lesson persists independently");

        const auto loaded = load_snapshot(snapshot);
        check(loaded.status == SnapshotStatus::Ok && loaded.entries.size() == 2,
              "Knowledge survives snapshot reload");

        Query query{};
        query.text = "A star admissible heuristic optimal path";
        query.max_results = 5;
        const auto hits = search(loaded.entries, query);
        check(!hits.hits.empty() &&
              loaded.entries[hits.hits.front().entry_index].id == preview.drafts[0].id,
              "Persistent knowledge can be retrieved by relevant terms");

        Entry duplicate{};
        const auto& draft = preview.drafts[0];
        duplicate.id = "different-id";
        duplicate.kind = draft.kind;
        duplicate.trust = Trust::Unverified;
        duplicate.license = LicenseState::Unknown;
        duplicate.title = draft.title;
        duplicate.summary = draft.summary;
        duplicate.content = draft.content;
        duplicate.tags = draft.tags;
        duplicate.source_ref = draft.source_ref;
        duplicate.evidence_ref = draft.evidence_ref;
        const auto dup = find_duplicates(loaded.entries, duplicate);
        check(dup.valid_input && !dup.matches.empty() && dup.matches.front().exact,
              "Duplicate detection identifies repeated algorithm knowledge");
    }

    const auto reloaded = load_snapshot(snapshot);
    check(reloaded.status == SnapshotStatus::Ok && reloaded.entries.size() == 2,
          "Restart-style reload retains both approved knowledge records");

    std::filesystem::remove_all(root, ec);
    std::cout << "SUMMARY passed=" << passed << " failed=" << failed << "\n";
    return failed == 0 ? 0 : 1;
}
