#include "../Source/Core/mtb_ai_evidence.hpp"

int main() {
    using namespace mtb::ai;
    EvidenceGatedIntelligence ai;

    MemoryEpisode episode;
    episode.id = "episode-1";
    episode.studio = StudioDomain::Asset3D;
    episode.goal = "stage character mesh";
    episode.strategy = "strategy:validated-mesh";
    episode.outcome = EpisodeOutcome::Succeeded;
    episode.lesson = "Use bounded staging and validate mesh indices.";
    episode.tags = {"mesh", "staging"};
    episode.quality_score = 1.0;
    if (!ai.record_outcome(episode)) return 1;
    if (ai.core().knowledge().find("strategy:validated-mesh")) return 2;

    LocalKnowledgeEntry candidate;
    candidate.id = "strategy:validated-mesh";
    candidate.domain = "asset3d";
    candidate.title = "Validated mesh staging";
    candidate.summary = "Stage meshes within memory limits and validate indices.";
    candidate.tags = {"mesh", "staging", "validation"};
    candidate.provenance = "verified-evidence";
    candidate.verified = true;

    if (ai.promote_if_verified(candidate, StudioDomain::Asset3D)) return 3;

    auto add = [&](const char* id, const char* run, const char* suite,
                   EvidenceOutcome outcome) {
        StrategyEvidence e;
        e.evidence_id = id;
        e.strategy_id = candidate.id;
        e.studio = StudioDomain::Asset3D;
        e.kind = EvidenceKind::IntegrationTest;
        e.outcome = outcome;
        e.run_id = run;
        e.suite = suite;
        e.source_revision = "revision-123";
        e.artifact_hash = "sha256:test-fixture";
        e.provenance = "automated-regression";
        e.quality_score = outcome == EvidenceOutcome::Passed ? 0.95 : 0.0;
        return ai.record_evidence(e);
    };

    if (!add("evidence-1", "run-1", "mesh-import", EvidenceOutcome::Passed)) return 4;
    if (!add("evidence-2", "run-2", "mesh-import", EvidenceOutcome::Passed)) return 5;
    if (ai.promote_if_verified(candidate, StudioDomain::Asset3D)) return 6;
    if (!add("evidence-3", "run-3", "runtime-handoff", EvidenceOutcome::Passed)) return 7;
    if (!ai.promote_if_verified(candidate, StudioDomain::Asset3D)) return 8;
    if (!ai.core().knowledge().find(candidate.id)) return 9;

    // A later independent failure revokes eligibility for subsequent updates.
    if (!add("evidence-4", "run-4", "runtime-handoff", EvidenceOutcome::Failed)) return 10;
    if (ai.assess(candidate.id, StudioDomain::Asset3D).eligible_for_verified_promotion) return 11;
    return 0;
}
