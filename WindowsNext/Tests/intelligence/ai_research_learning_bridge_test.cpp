#include "../../Source/Core/intelligence/ai_research_learning_bridge.hpp"

#include <filesystem>
#include <functional>
#include <iostream>
#include <string>
#include <thread>

using namespace mtb::ai::v2;
using namespace mtb::ai::v2::research;

int main() {
    ResearchQuarantine quarantine;
    ResearchEvidence evidence;
    evidence.id = "research:formula:001";
    evidence.title = "Sparse attention formula";
    evidence.body = "softmax(QK^T / sqrt(d))V";
    evidence.kind = EvidenceKind::Formula;
    evidence.studio_scope = "Shared";
    evidence.source_url = "https://example.org/paper";
    evidence.source_title = "Attention research";
    evidence.source_publisher = "Example publisher";
    evidence.source_version = "revision-1";
    evidence.retrieved_utc = "2026-12-24T00:00:00Z";
    evidence.provider = "Qwen";
    evidence.model_revision = "test-revision";

    const auto captured = quarantine.capture(evidence);
    if (!captured.accepted || !quarantine.mark_parsed(evidence.id)) return 1;

    // A captured or merely parsed provider response must not enter durable learning.
    EnhancedEpisodicMemoryStore premature_store(32);
    const auto denied = promote_approved_research(
        quarantine, evidence.id, premature_store, "unused-premature.learn", 1);
    if (denied.persisted || denied.accepted_for_learning) return 2;

    if (!quarantine.verify_provenance(evidence.id,
        VerificationAuthority::TrustedResolver, std::string(64, 'a'))) return 3;
    if (!quarantine.verify_licence(evidence.id,
        VerificationAuthority::TrustedResolver, "MIT",
        "https://example.org/licence", std::string(64, 'b'))) return 4;
    if (!quarantine.approve_for_knowledge(evidence.id,
        VerificationAuthority::HumanReviewer, "Reviewed source and licence evidence.")) return 5;

    const auto suffix = std::to_string(
        static_cast<unsigned long long>(
            std::hash<std::thread::id>{}(std::this_thread::get_id())));
    const auto path = std::filesystem::temp_directory_path() /
        ("mtb_ai_v2_research_bridge_" + suffix + ".learn");
    std::error_code ignored;
    std::filesystem::remove(path, ignored);
    auto backup = path;
    backup += ".bak";
    std::filesystem::remove(backup, ignored);

    EnhancedEpisodicMemoryStore store(32);
    if (promote_approved_research(quarantine, "absent", store, path, 40).persisted) return 15;
    std::filesystem::create_directory(path);
    const auto failed = promote_approved_research(quarantine, evidence.id, store, path, 41);
    if (failed.persisted || failed.accepted_for_learning || store.size() != 0) return 16;
    std::filesystem::remove(path, ignored);
    auto edited_copy = quarantine.approved_for_studio("Game").front();
    edited_copy.body = "Unreviewed replacement";
    const auto promoted = promote_approved_research(
        quarantine, edited_copy.id, store, path, 42);
    if (!promoted.accepted_for_learning || !promoted.persisted) return 6;

    // Simulate process restart: destroy the first store and reload into a fresh instance.
    EnhancedEpisodicMemoryStore restarted_store(32);
    if (!restarted_store.load_from_file_with_backup(path)) return 7;
    const auto recalled = restarted_store.recall(
        "sparse attention formula", StudioDomain::Game, 8, false,
        RecallPurpose::AllEvidence);
    if (recalled.size() != 1) return 8;
    if (recalled.front().formula != evidence.body) return 9;
    if (recalled.front().verified) return 10; // Human approval is not correctness proof.
    if (recalled.front().outcome != LearningOutcome::Partial) return 11;
    if (recalled.front().provenance.find(evidence.source_url) == std::string::npos) return 12;
    if (recalled.front().licence.find("MIT") == std::string::npos) return 13;

    // Re-promoting the same evidence is idempotent and leaves one durable record.
    const auto duplicate = promote_approved_research(
        quarantine, evidence.id, restarted_store, path, 42);
    if (duplicate.accepted_for_learning || !duplicate.duplicate_or_unchanged ||
        !duplicate.persisted) return 14;

    std::filesystem::remove(path, ignored);
    std::filesystem::remove(backup, ignored);
    std::cout << "Research-to-learning persistence tests passed.\n";
    return 0;
}
