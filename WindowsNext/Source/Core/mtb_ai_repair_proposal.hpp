#pragma once
// MTBStudioX Pro — evidence-gated, approval-controlled repair proposals.
// C++17, header-only. This module plans and records repairs; it never edits,
// executes, commits, merges or deploys source code.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace mtb::ai::repair {

enum class FindingKind : std::uint8_t {
    CompileError, TestFailure, StaticAnalysis, MissingDefinition,
    UnresolvedDependency, Regression, Performance
};
enum class ProposalState : std::uint8_t {
    Draft, EvidenceRequired, ReadyForReview, Approved, Rejected,
    Applied, Verified, Failed, RolledBack
};
enum class EvidenceKind : std::uint8_t {
    CompilerDiagnostic, TestLog, StaticAnalysisReport, Benchmark,
    SourceReference, LicenseRecord, HashRecord, HumanReview
};
enum class ChangeRisk : std::uint8_t { Low, Moderate, High, Critical };

struct RepairFinding {
    std::string id;
    FindingKind kind = FindingKind::CompileError;
    std::string source_revision;
    std::string file;
    std::uint32_t line = 0;
    std::string summary;
    std::string diagnostic_fingerprint;
    std::string owner_domain;
};

struct RepairEvidence {
    EvidenceKind kind = EvidenceKind::CompilerDiagnostic;
    std::string reference;
    std::string content_hash;
    std::string source_revision;
    bool verified = false;
};

struct RepairProposal {
    std::string id;
    std::string finding_id;
    std::string source_revision;
    std::string target_branch;
    std::vector<std::string> affected_files;
    std::string rationale;
    std::string proposed_change_summary;
    std::string rollback_reference;
    ChangeRisk risk = ChangeRisk::Moderate;
    ProposalState state = ProposalState::Draft;
    bool requires_human_approval = true;
    bool tests_passed = false;
    bool build_passed = false;
    bool rollback_verified = false;
    std::vector<RepairEvidence> evidence;
    std::vector<std::string> validation_commands;
    std::vector<std::string> warnings;
};

struct RepairLedgerReport {
    std::size_t findings = 0;
    std::size_t proposals = 0;
    std::size_t evidence_records = 0;
    std::size_t ready_for_review = 0;
    std::size_t rejected_records = 0;
    std::vector<std::string> warnings;
};

class RepairProposalLedger {
    static constexpr std::size_t kMaxFindings = 8192;
    static constexpr std::size_t kMaxProposals = 8192;
    static constexpr std::size_t kMaxEvidence = 64;
    static constexpr std::size_t kMaxFiles = 128;
    static constexpr std::size_t kMaxText = 4096;
    std::string repository_id_;
    std::vector<RepairFinding> findings_;
    std::vector<RepairProposal> proposals_;

    static bool bounded(const std::string& s, std::size_t max, bool required = true) {
        return (!required || !s.empty()) && s.size() <= max;
    }
    static bool safe_relative_path(const std::string& path) {
        if (path.empty() || path.size() > 512 || path.front() == '/' ||
            path.find('\\') != std::string::npos || path.find(':') != std::string::npos)
            return false;
        std::size_t start = 0;
        while (start < path.size()) {
            const auto end = path.find('/', start);
            const auto part = path.substr(start, end == std::string::npos
                ? std::string::npos : end - start);
            if (part.empty() || part == "." || part == "..") return false;
            start = end == std::string::npos ? path.size() : end + 1;
        }
        return true;
    }
    std::size_t finding_index(const std::string& id) const {
        for (std::size_t i = 0; i < findings_.size(); ++i)
            if (findings_[i].id == id) return i;
        return findings_.size();
    }
    std::size_t proposal_index(const std::string& id) const {
        for (std::size_t i = 0; i < proposals_.size(); ++i)
            if (proposals_[i].id == id) return i;
        return proposals_.size();
    }
    static bool valid_state_transition(ProposalState from, ProposalState to) {
        switch (from) {
        case ProposalState::Draft:
            return to == ProposalState::EvidenceRequired || to == ProposalState::ReadyForReview ||
                   to == ProposalState::Rejected;
        case ProposalState::EvidenceRequired:
            return to == ProposalState::ReadyForReview || to == ProposalState::Rejected;
        case ProposalState::ReadyForReview:
            return to == ProposalState::Approved || to == ProposalState::Rejected;
        case ProposalState::Approved:
            return to == ProposalState::Applied || to == ProposalState::Rejected;
        case ProposalState::Applied:
            return to == ProposalState::Verified || to == ProposalState::Failed ||
                   to == ProposalState::RolledBack;
        case ProposalState::Failed:
            return to == ProposalState::RolledBack;
        default:
            return false;
        }
    }
    bool has_verified_evidence(const RepairProposal& p) const {
        for (const auto& e : p.evidence)
            if (e.verified && e.source_revision == p.source_revision &&
                !e.reference.empty() && !e.content_hash.empty()) return true;
        return false;
    }

public:
    explicit RepairProposalLedger(std::string repository_id)
        : repository_id_(std::move(repository_id)) {}

    const std::vector<RepairFinding>& findings() const noexcept { return findings_; }
    const std::vector<RepairProposal>& proposals() const noexcept { return proposals_; }

    bool add_finding(const RepairFinding& finding) {
        if (!bounded(repository_id_, 256) || !bounded(finding.id, 128) ||
            !bounded(finding.source_revision, 128) || !safe_relative_path(finding.file) ||
            finding.line == 0 || !bounded(finding.summary, kMaxText) ||
            !bounded(finding.diagnostic_fingerprint, 256) ||
            !bounded(finding.owner_domain, 128) || finding_index(finding.id) != findings_.size() ||
            findings_.size() >= kMaxFindings ||
            static_cast<unsigned>(finding.kind) > static_cast<unsigned>(FindingKind::Performance))
            return false;
        findings_.push_back(finding);
        return true;
    }

    bool add_proposal(const RepairProposal& proposal) {
        if (!bounded(proposal.id, 128) || !bounded(proposal.finding_id, 128) ||
            !bounded(proposal.source_revision, 128) || !bounded(proposal.target_branch, 128) ||
            !bounded(proposal.rationale, kMaxText) ||
            !bounded(proposal.proposed_change_summary, kMaxText) ||
            !bounded(proposal.rollback_reference, 512) ||
            proposal.affected_files.empty() || proposal.affected_files.size() > kMaxFiles ||
            proposal.validation_commands.size() > 32 || proposal.evidence.size() > kMaxEvidence ||
            finding_index(proposal.finding_id) == findings_.size() ||
            proposal_index(proposal.id) != proposals_.size() ||
            proposals_.size() >= kMaxProposals ||
            static_cast<unsigned>(proposal.risk) > static_cast<unsigned>(ChangeRisk::Critical))
            return false;
        const auto& finding = findings_[finding_index(proposal.finding_id)];
        if (finding.source_revision != proposal.source_revision) return false;
        for (const auto& file : proposal.affected_files)
            if (!safe_relative_path(file)) return false;
        for (const auto& command : proposal.validation_commands)
            if (!bounded(command, 512)) return false;
        if (proposal.state != ProposalState::Draft || !proposal.requires_human_approval)
            return false;
        proposals_.push_back(proposal);
        return true;
    }

    bool add_evidence(const std::string& proposal_id, const RepairEvidence& evidence) {
        const auto index = proposal_index(proposal_id);
        if (index == proposals_.size() || !bounded(evidence.reference, 1024) ||
            !bounded(evidence.content_hash, 256) || !bounded(evidence.source_revision, 128) ||
            evidence.source_revision != proposals_[index].source_revision ||
            static_cast<unsigned>(evidence.kind) > static_cast<unsigned>(EvidenceKind::HumanReview))
            return false;
        auto& proposal = proposals_[index];
        if (proposal.evidence.size() >= kMaxEvidence ||
            proposal.state == ProposalState::Applied || proposal.state == ProposalState::Verified ||
            proposal.state == ProposalState::Rejected || proposal.state == ProposalState::RolledBack)
            return false;
        proposal.evidence.push_back(evidence);
        return true;
    }

    bool transition(const std::string& proposal_id, ProposalState next,
                    bool human_approval = false) {
        const auto index = proposal_index(proposal_id);
        if (index == proposals_.size()) return false;
        auto& p = proposals_[index];
        if (!valid_state_transition(p.state, next)) return false;
        if (next == ProposalState::ReadyForReview && !has_verified_evidence(p)) return false;
        if (next == ProposalState::Approved &&
            (!human_approval || p.risk == ChangeRisk::Critical || !p.requires_human_approval))
            return false;
        if (next == ProposalState::Applied && p.state != ProposalState::Approved) return false;
        if (next == ProposalState::Verified &&
            (p.state != ProposalState::Applied || !p.tests_passed || !p.build_passed))
            return false;
        if (next == ProposalState::RolledBack &&
            (p.rollback_reference.empty() || !p.rollback_verified)) return false;
        p.state = next;
        return true;
    }

    bool record_validation(const std::string& proposal_id, bool build_passed,
                           bool tests_passed, bool rollback_verified) {
        const auto index = proposal_index(proposal_id);
        if (index == proposals_.size() || proposals_[index].state != ProposalState::Applied)
            return false;
        auto& p = proposals_[index];
        p.build_passed = build_passed;
        p.tests_passed = tests_passed;
        p.rollback_verified = rollback_verified;
        return true;
    }

    RepairLedgerReport validate() const {
        RepairLedgerReport report;
        report.findings = findings_.size();
        report.proposals = proposals_.size();
        for (const auto& p : proposals_) {
            report.evidence_records += p.evidence.size();
            if (p.state == ProposalState::ReadyForReview) ++report.ready_for_review;
            if (p.state == ProposalState::Draft || p.state == ProposalState::EvidenceRequired)
                report.warnings.push_back("Proposal " + p.id + " is not ready for review.");
            if (p.risk == ChangeRisk::Critical)
                report.warnings.push_back("Critical-risk proposal " + p.id + " requires manual specialist handling.");
        }
        return report;
    }
};

} // namespace mtb::ai::repair
