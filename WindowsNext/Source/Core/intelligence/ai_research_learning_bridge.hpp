#pragma once

// MTBStudioX Pro — reviewed research to durable learning-store bridge.
// C++20. Converts approved reference evidence; it never executes source code.
#include "ai_knowledge_learning.hpp"
#include "ai_research_quarantine.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <utility>

namespace mtb::ai::v2::research {

struct PromotionResult {
    bool accepted_for_learning = false;
    bool persisted = false;
    bool duplicate_or_unchanged = false;
    std::string reason;
    std::string learning_record_id;
};

inline bool map_studio_scope(const std::string& scope, StudioDomain& out) {
    if (scope == "Shared") out = StudioDomain::Shared;
    else if (scope == "Game") out = StudioDomain::Game;
    else if (scope == "Asset3D") out = StudioDomain::Asset3D;
    else if (scope == "Animation") out = StudioDomain::Animation;
    else if (scope == "Movie") out = StudioDomain::Movie;
    else if (scope == "Simulation") out = StudioDomain::Simulation;
    else return false;
    return true;
}

inline PromotionResult promote_approved_research(
    const ResearchEvidence& evidence,
    EnhancedEpisodicMemoryStore& store,
    const std::filesystem::path& durable_store_path,
    std::uint64_t tick) {

    PromotionResult result;
    result.learning_record_id = "research:" + evidence.content_fingerprint;

    if (evidence.state != ReviewState::ReviewApproved ||
        evidence.provenance_authority == VerificationAuthority::None ||
        evidence.licence_authority == VerificationAuthority::None ||
        evidence.source_url.empty() || evidence.source_content_sha256.size() != 64 ||
        evidence.licence_spdx.empty() || evidence.licence_evidence_url.empty() ||
        evidence.licence_evidence_sha256.size() != 64 ||
        evidence.content_fingerprint.size() != 16) {
        result.reason = "Research must have approved review, provenance and licence evidence.";
        return result;
    }

    StudioDomain studio = StudioDomain::Shared;
    if (!map_studio_scope(evidence.studio_scope, studio)) {
        result.reason = "Unknown studio scope; refusing cross-domain promotion.";
        return result;
    }

    // The existing learning store caps individual text fields at 64 KiB.
    // Refuse oversized material rather than silently truncating source evidence.
    constexpr std::size_t kStoreFieldLimit = 65536;
    if (evidence.body.empty() || evidence.body.size() > kStoreFieldLimit ||
        evidence.title.size() > kStoreFieldLimit ||
        evidence.evidence_notes.size() > kStoreFieldLimit) {
        result.reason = "Research body or metadata exceeds durable learning-store limits.";
        return result;
    }

    AlgorithmLearningRecord record;
    record.id = result.learning_record_id;
    record.studio = studio;
    record.algorithm_id = result.learning_record_id;
    record.profile_name = evidence.title;
    record.parameters_summary = "Research provider=" + evidence.provider +
        "; model_revision=" + evidence.model_revision +
        "; source_version=" + evidence.source_version;
    record.outcome = LearningOutcome::Partial; // Research is not benchmark success.
    record.why_explanation = evidence.evidence_notes;
    if (evidence.kind == EvidenceKind::Algorithm ||
        evidence.kind == EvidenceKind::Pseudocode ||
        evidence.kind == EvidenceKind::Explanation) {
        record.why_explanation += (record.why_explanation.empty() ? "" : "\n");
        record.why_explanation += evidence.body;
    } else if (evidence.kind == EvidenceKind::Formula) {
        record.formula = evidence.body;
    } else if (evidence.kind == EvidenceKind::CodeExcerpt) {
        record.implementation_reference = evidence.body;
    } else {
        result.reason = "Unsupported research evidence kind.";
        return result;
    }

    record.provenance = "source_url=" + evidence.source_url +
        "; source_title=" + evidence.source_title +
        "; publisher=" + evidence.source_publisher +
        "; source_version=" + evidence.source_version +
        "; retrieved_utc=" + evidence.retrieved_utc +
        "; source_sha256=" + evidence.source_content_sha256 +
        "; provider=" + evidence.provider +
        "; model_revision=" + evidence.model_revision;
    record.licence = "SPDX=" + evidence.licence_spdx +
        "; evidence_url=" + evidence.licence_evidence_url +
        "; evidence_sha256=" + evidence.licence_evidence_sha256;
    record.quality_score = 0.0;
    record.verified = false; // Human review approves ingestion, not algorithm correctness.
    record.tick = tick;
    record.tags = {"research-approved", "unbenchmarked"};
    if (!evidence.provider.empty() && evidence.provider.size() <= 120)
        record.tags.push_back("provider-" + evidence.provider);

    if (record.why_explanation.size() > kStoreFieldLimit ||
        record.formula.size() > kStoreFieldLimit ||
        record.implementation_reference.size() > kStoreFieldLimit ||
        record.provenance.size() > kStoreFieldLimit ||
        record.licence.size() > kStoreFieldLimit ||
        record.parameters_summary.size() > kStoreFieldLimit) {
        result.reason = "Combined research metadata exceeds durable learning-store field limits.";
        return result;
    }

    // Record() can return false for an already-present unchanged duplicate.
    // In either case, save the store: a prior in-memory record may still need flushing.
    const auto expected_id = record.id;
    const auto target_studio = record.studio;
    const bool recorded = store.record(std::move(record));
    bool existing_record_found = recorded;
    if (!recorded) {
        const auto existing = store.recall(expected_id, target_studio,
            16384, false, RecallPurpose::AllEvidence);
        for (const auto& item : existing) {
            if (item.id == expected_id) {
                existing_record_found = true;
                break;
            }
        }
    }
    if (!existing_record_found) {
        result.reason = "Learning store rejected the record; no matching durable entry exists.";
        return result;
    }
    result.duplicate_or_unchanged = !recorded;
    result.accepted_for_learning = recorded;
    if (!store.save_to_file(durable_store_path)) {
        result.reason = recorded
            ? "Accepted in memory, but durable save failed; retry save before shutdown."
            : "Record was unchanged or duplicate, and durable save failed.";
        return result;
    }

    result.persisted = true;
    result.reason = recorded
        ? "Approved research mapped into the durable learning store; correctness remains unverified."
        : "Existing learning record was unchanged; durable store saved successfully.";
    return result;
}

} // namespace mtb::ai::v2::research
