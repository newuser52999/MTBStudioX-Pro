#include "../../Source/Core/intelligence/ai_research_quarantine.hpp"
#include <iostream>
#include <string>

using namespace mtb::ai::v2::research;

int main() {
    ResearchQuarantine queue;
    ResearchEvidence item;
    item.id = "research:qwen:001";
    item.title = "Sparse attention algorithm";
    item.body = "Reference formula and algorithm description; not executable.";
    item.kind = EvidenceKind::Algorithm;
    item.studio_scope = "Shared";
    item.source_url = "https://example.org/paper";
    item.source_title = "Sparse attention paper";
    item.source_publisher = "Example publisher";
    item.source_version = "v1";
    item.retrieved_utc = "2026-12-24T00:00:00Z";
    item.provider = "Qwen";
    item.model_revision = "test-model-revision";

    const auto captured = queue.capture(item);
    if (!captured.accepted || captured.duplicate) return 1;
    if (queue.approved_for_studio("Game").size() != 0) return 2;
    if (queue.verify_licence(item.id, VerificationAuthority::HumanReviewer,
        "MIT", "https://example.org/licence", std::string(64, 'a'))) return 3;
    if (!queue.mark_parsed(item.id)) return 4;
    if (queue.verify_provenance(item.id, static_cast<VerificationAuthority>(255),
        std::string(64, 'b'))) return 14;
    if (!queue.verify_provenance(item.id, VerificationAuthority::TrustedResolver,
        std::string(64, 'b'))) return 5;
    if (queue.verify_licence(item.id, static_cast<VerificationAuthority>(255),
        "MIT", "https://example.org/licence", std::string(64, 'c'))) return 15;
    if (!queue.verify_licence(item.id, VerificationAuthority::TrustedResolver,
        "MIT", "https://example.org/licence", std::string(64, 'c'))) return 6;
    if (queue.approve_for_knowledge(item.id, VerificationAuthority::TrustedResolver,
        "automated approval must not pass")) return 7;
    if (!queue.approve_for_knowledge(item.id, VerificationAuthority::HumanReviewer,
        "Source and licence evidence reviewed.")) return 8;
    if (queue.approved_for_studio("Game").size() != 1 ||
        queue.approved_for_studio("Movie").size() != 1) return 9;

    const auto duplicate = queue.capture(item);
    if (!duplicate.accepted || !duplicate.duplicate ||
        duplicate.record_id != item.id || queue.size() != 1) return 10;

    ResearchEvidence malformed = item;
    malformed.id = "research:bad";
    malformed.body.assign(300u * 1024u, 'x');
    if (queue.capture(std::move(malformed)).accepted) return 11;

    ResearchEvidence second = item;
    second.id = "research:second";
    second.body = "A different algorithm with uncertain licence.";
    second.source_version = "v2";
    if (!queue.capture(second).accepted || !queue.reject(second.id,
        "Licence could not be independently verified.")) return 12;
    if (queue.approved_for_studio("Animation").size() != 1) return 13;

    std::cout << "Research quarantine tests passed.\n";
    return 0;
}
