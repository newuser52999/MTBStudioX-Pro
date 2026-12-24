#include "mtbx/hi/knowledge_quality.hpp"
#include "mtbx/hi/text_import.hpp"

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace {
using namespace mtbx::hi::knowledge;
constexpr std::size_t kMaxDocumentBytes = 4u * 1024u * 1024u;

const char* kind_name(Kind kind) noexcept {
    switch (kind) {
        case Kind::Formula: return "formula";
        case Kind::Algorithm: return "algorithm";
        case Kind::SourceReference: return "source-reference";
        case Kind::Benchmark: return "benchmark";
        case Kind::FailureLesson: return "failure-lesson";
        case Kind::DesignDecision: return "design-decision";
    }
    return "unknown";
}

bool read_bounded_text(const std::filesystem::path& path, std::string& output) {
    std::error_code ec;
    const auto size = std::filesystem::file_size(path, ec);
    if (ec || size > kMaxDocumentBytes) return false;
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    output.clear();
    output.reserve(static_cast<std::size_t>(size));
    char buffer[8192];
    while (input) {
        input.read(buffer, static_cast<std::streamsize>(sizeof(buffer)));
        const auto count = input.gcount();
        if (count <= 0) break;
        const auto bytes = static_cast<std::size_t>(count);
        if (bytes > kMaxDocumentBytes - output.size()) {
            output.clear();
            return false;
        }
        output.append(buffer, bytes);
    }
    return !input.bad() && !output.empty();
}

void usage() {
    std::cout
        << "MTB Hybrid Intelligence Learning Workbench (offline)\n"
        << "Usage:\n"
        << "  mtb_hi_learn import <snapshot> <document-id> <source-ref> <file.txt>\n"
        << "  mtb_hi_learn search <snapshot> <query>\n"
        << "  mtb_hi_learn stats <snapshot>\n"
        << "Each imported section is stored only after a separate interactive approval.\n";
}

int import_text(const std::string& snapshot, const std::string& document_id,
                const std::string& source_ref, const std::filesystem::path& input_path) {
    std::string text;
    if (!read_bounded_text(input_path, text)) {
        std::cerr << "Import refused: file missing, unreadable, or larger than 4 MiB.\n";
        return 2;
    }

    const auto preview = preview_txt(document_id, source_ref, text);
    if (preview.status != TextImportStatus::Ok) {
        std::cerr << "TXT preview failed: " << text_import_status_name(preview.status)
                  << ": " << preview.message << "\n";
        return 2;
    }

    std::cout << "Previewed " << preview.drafts.size()
              << " section(s). Nothing has been saved yet.\n";

    auto existing = load_snapshot(snapshot);
    if (existing.status != SnapshotStatus::Ok &&
        existing.status != SnapshotStatus::OpenError) {
        std::cerr << "Existing snapshot is not valid; refusing import: "
                  << snapshot_status_name(existing.status) << "\n";
        return 3;
    }
    std::size_t saved = 0;
    for (const auto& draft : preview.drafts) {
        Entry candidate{};
        candidate.id = draft.id;
        candidate.kind = draft.kind;
        candidate.trust = Trust::Unverified;
        candidate.license = LicenseState::Unknown;
        candidate.title = draft.title;
        candidate.summary = draft.summary;
        candidate.content = draft.content;
        candidate.tags = draft.tags;
        candidate.source_ref = draft.source_ref;
        candidate.evidence_ref = draft.evidence_ref;

        const auto latest = load_snapshot(snapshot);
        if (latest.status != SnapshotStatus::Ok &&
            latest.status != SnapshotStatus::OpenError) {
            std::cerr << "Snapshot changed or became invalid during import; stopping.\\n";
            return 3;
        }
        const auto duplicates = find_duplicates(latest.entries, candidate);
        std::cout << "\n[" << kind_name(draft.kind) << "] " << draft.title
                  << "\nID: " << draft.id
                  << "\nSource: " << draft.source_ref << "\n";
        if (duplicates.valid_input && !duplicates.matches.empty()) {
            std::cout << "Possible duplicate(s):\n";
            for (const auto& match : duplicates.matches) {
                std::cout << "  " << match.entry_id << " similarity="
                          << match.similarity << (match.exact ? " exact" : "") << "\n";
            }
        }
        std::cout << "This will be retained as UNVERIFIED reference knowledge. "
                     "It will not execute code or train model weights.\n"
                     "Store this section? [y/N] ";
        std::string answer;
        if (!std::getline(std::cin, answer)) break;
        if (answer != "y" && answer != "Y") {
            std::cout << "Skipped: " << draft.id << "\n";
            continue;
        }

        const auto result = approve_and_store(snapshot, draft, true);
        std::cout << intake_status_name(result.status) << ": " << result.message << "\n";
        if (result.status == IntakeStatus::Saved) ++saved;
        else if (result.status == IntakeStatus::SnapshotUnavailable ||
                 result.status == IntakeStatus::SaveFailed) return 4;
    }

    std::cout << "\nImport finished. Newly saved sections: " << saved
              << ". All entries remain unverified until separately reviewed.\n";
    return 0;
}

int search_knowledge(const std::string& snapshot, const std::string& query_text) {
    const auto loaded = load_snapshot(snapshot);
    if (loaded.status != SnapshotStatus::Ok) {
        std::cerr << "Cannot search snapshot: " << snapshot_status_name(loaded.status)
                  << " " << loaded.message << "\n";
        return 3;
    }
    Query query{};
    query.text = query_text;
    query.max_results = 20;
    query.require_verified = false;
    query.require_approved_license = false;
    const auto result = search(loaded.entries, query);
    std::cout << "Matches: " << result.hits.size()
              << " | filtered: " << result.filtered_count << "\n";
    for (const auto& hit : result.hits) {
        const auto& entry = loaded.entries[hit.entry_index];
        std::cout << "\n" << entry.title << " [" << entry.id << "]"
                  << "\nScore: " << hit.score
                  << "\nTrust: unverified/review state is stored per entry"
                  << "\nSource: " << entry.source_ref
                  << "\n" << entry.summary << "\n";
    }
    return 0;
}

int show_stats(const std::string& snapshot) {
    const auto loaded = load_snapshot(snapshot);
    if (loaded.status == SnapshotStatus::OpenError) {
        std::cout << "Knowledge library has not been created yet.\n";
        return 0;
    }
    if (loaded.status != SnapshotStatus::Ok) {
        std::cerr << "Cannot read snapshot: " << snapshot_status_name(loaded.status)
                  << " " << loaded.message << "\n";
        return 3;
    }
    std::size_t unverified = 0, licensed = 0, verified = 0, retired = 0;
    for (const auto& entry : loaded.entries) {
        if (entry.trust == Trust::Unverified) ++unverified;
        if (entry.license == LicenseState::Approved) ++licensed;
        if (entry.trust == Trust::Verified) ++verified;
        if (entry.retired) ++retired;
    }
    std::cout << "Knowledge entries: " << loaded.entries.size()
              << "\nUnverified: " << unverified
              << "\nVerified: " << verified
              << "\nLicence-approved: " << licensed
              << "\nRetired: " << retired << "\n";
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    if (argc < 3) { usage(); return 1; }
    const std::string command = argv[1];
    const std::string snapshot = argv[2];
    if (command == "import" && argc == 6)
        return import_text(snapshot, argv[3], argv[4], argv[5]);
    if (command == "search" && argc == 4)
        return search_knowledge(snapshot, argv[3]);
    if (command == "stats" && argc == 3)
        return show_stats(snapshot);
    usage();
    return 1;
}
