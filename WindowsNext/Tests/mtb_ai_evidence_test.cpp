#include "../Source/Core/mtb_ai_evidence.hpp"
#include <limits>
#include <string>

int main() {
    using namespace mtb::ai;
    StrategyEvidenceLedger ledger;
    auto add = [&](const char* id, const char* run, const char* suite,
                   EvidenceOutcome outcome, double quality) {
        StrategyEvidence e;
        e.evidence_id = id;
        e.strategy_id = "strategy:staged-mesh";
        e.studio = StudioDomain::Asset3D;
        e.kind = EvidenceKind::IntegrationTest;
        e.outcome = outcome;
        e.run_id = run;
        e.suite = suite;
        e.source_revision = "abc123";
        e.artifact_hash = "sha256:fixture";
        e.provenance = "local-test-run";
        e.quality_score = quality;
        return ledger.record(e);
    };

    if (!add("e1", "run-1", "asset-import", EvidenceOutcome::Passed, 0.95)) return 1;
    // Same run, different evidence ID: must not count as a second independent pass.
    if (!add("e2", "run-1", "runtime-handoff", EvidenceOutcome::Passed, 1.0)) return 2;
    auto assessment = ledger.assess("strategy:staged-mesh", StudioDomain::Asset3D);
    if (assessment.independent_passes != 1 || assessment.distinct_passing_suites != 2 ||
        assessment.eligible_for_verified_promotion) return 3;

    if (!add("e3", "run-2", "asset-import", EvidenceOutcome::Passed, 0.90)) return 4;
    if (!add("e4", "run-3", "runtime-handoff", EvidenceOutcome::Passed, 0.92)) return 5;
    assessment = ledger.assess("strategy:staged-mesh", StudioDomain::Asset3D);
    if (assessment.independent_passes != 3 || assessment.distinct_passing_suites != 2 ||
        !assessment.eligible_for_verified_promotion) return 6;

    if (!add("e5", "run-4", "runtime-handoff", EvidenceOutcome::Failed, 0.0)) return 7;
    assessment = ledger.assess("strategy:staged-mesh", StudioDomain::Asset3D);
    if (assessment.eligible_for_verified_promotion || assessment.independent_failures != 1) return 8;

    StrategyEvidence invalid;
    invalid.evidence_id = "bad";
    invalid.strategy_id = "strategy:staged-mesh";
    invalid.run_id = "run-bad";
    invalid.suite = "suite";
    invalid.source_revision = "abc123";
    invalid.provenance = "test";
    invalid.quality_score = std::numeric_limits<double>::quiet_NaN();
    if (ledger.record(invalid)) return 9;
    if (ledger.record(invalid)) return 10;
    return 0;
}
