#include "../Source/Core/mtb_ai_repair_proposal.hpp"

int main() {
    using namespace mtb::ai::repair;
    RepairProposalLedger ledger("newuser52999/MTBStudioX-Pro");

    RepairFinding finding;
    finding.id = "F-001";
    finding.kind = FindingKind::CompileError;
    finding.source_revision = "rev-123";
    finding.file = "WindowsNext/Source/Core/example.cpp";
    finding.line = 42;
    finding.summary = "Compiler reports unresolved symbol.";
    finding.diagnostic_fingerprint = "diag-sha256-example";
    finding.owner_domain = "Game";
    if (!ledger.add_finding(finding)) return 1;
    if (ledger.add_finding(finding)) return 2;

    RepairProposal proposal;
    proposal.id = "P-001";
    proposal.finding_id = finding.id;
    proposal.source_revision = finding.source_revision;
    proposal.target_branch = "codex/isolated-repair";
    proposal.affected_files = {finding.file};
    proposal.rationale = "The call site references a declared but unimplemented method.";
    proposal.proposed_change_summary = "Add the missing implementation after interface review.";
    proposal.rollback_reference = "git-ref:before-repair";
    proposal.risk = ChangeRisk::Moderate;
    proposal.validation_commands = {"cmake --build build --target example_test",
                                    "ctest --test-dir build -R example_test"};
    if (!ledger.add_proposal(proposal)) return 3;

    if (ledger.transition("P-001", ProposalState::ReadyForReview)) return 4;
    RepairEvidence evidence;
    evidence.kind = EvidenceKind::CompilerDiagnostic;
    evidence.reference = "artifact://build/diagnostic-001";
    evidence.content_hash = "sha256:diagnostic";
    evidence.source_revision = "rev-123";
    evidence.verified = true;
    if (!ledger.add_evidence("P-001", evidence)) return 5;
    if (!ledger.transition("P-001", ProposalState::ReadyForReview)) return 6;
    if (ledger.transition("P-001", ProposalState::Approved, false)) return 7;
    if (!ledger.transition("P-001", ProposalState::Approved, true)) return 8;
    if (!ledger.transition("P-001", ProposalState::Applied)) return 9;
    if (ledger.transition("P-001", ProposalState::Verified)) return 10;
    if (!ledger.record_validation("P-001", true, true, true)) return 11;
    if (!ledger.transition("P-001", ProposalState::Verified)) return 12;

    RepairProposal bad = proposal;
    bad.id = "P-002";
    bad.affected_files = {"../outside.cpp"};
    if (ledger.add_proposal(bad)) return 13;
    bad = proposal;
    bad.id = "P-003";
    bad.source_revision = "stale-revision";
    if (ledger.add_proposal(bad)) return 14;
    bad = proposal;
    bad.id = "P-004";
    bad.requires_human_approval = false;
    if (ledger.add_proposal(bad)) return 15;

    RepairProposal critical = proposal;
    critical.id = "P-CRITICAL";
    critical.risk = ChangeRisk::Critical;
    if (!ledger.add_proposal(critical)) return 16;
    if (!ledger.add_evidence("P-CRITICAL", evidence)) return 17;
    if (!ledger.transition("P-CRITICAL", ProposalState::ReadyForReview)) return 18;
    if (ledger.transition("P-CRITICAL", ProposalState::Approved, true)) return 19;

    RepairProposal failed = proposal;
    failed.id = "P-ROLLBACK";
    if (!ledger.add_proposal(failed)) return 20;
    if (!ledger.add_evidence("P-ROLLBACK", evidence)) return 21;
    if (!ledger.transition("P-ROLLBACK", ProposalState::ReadyForReview)) return 22;
    if (!ledger.transition("P-ROLLBACK", ProposalState::Approved, true)) return 23;
    if (!ledger.transition("P-ROLLBACK", ProposalState::Applied)) return 24;
    if (!ledger.record_validation("P-ROLLBACK", false, false, true)) return 25;
    if (!ledger.transition("P-ROLLBACK", ProposalState::Failed)) return 26;
    if (!ledger.transition("P-ROLLBACK", ProposalState::RolledBack)) return 27;

    const auto report = ledger.validate();
    if (report.findings != 1 || report.proposals != 3 ||
        report.evidence_records != 3) return 28;
    return 0;
}
