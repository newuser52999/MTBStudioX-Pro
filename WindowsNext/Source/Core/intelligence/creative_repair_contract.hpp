#pragma once
// MTBStudioX Pro — Creative Project Diagnostics and Repair Contract.
// C++20, standard library only. Contract types only: no filesystem, network,
// project mutation, model invocation, or production changes are performed here.
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace mtb::ai::repair {

enum class CreativeDomain : std::uint8_t {
  VideoFilm, Game, MusicAudio, StageEnvironment, CharacterCreature,
  DimensionalWorkflow, AnimationMotion, MaterialsLightingVfx,
  PhysicsSimulation, AssetPipeline
};

enum class Severity : std::uint8_t { Info, Warning, Error, Critical };
enum class EvidenceKind : std::uint8_t {
  UserReport, StaticValidation, ReproducedFailure, RuntimeTelemetry,
  VisualComparison, AudioAnalysis, Benchmark, Unknown
};
enum class RepairRisk : std::uint8_t { Low, Medium, High, Destructive };
enum class RepairStage : std::uint8_t {
  Detected, Diagnosed, Proposed, Isolated, Tested,
  AwaitingApproval, Promoted, Rejected, RolledBack
};
enum class TestOutcome : std::uint8_t { NotRun, Passed, Failed, Inconclusive };

struct DiagnosticEvidence {
  EvidenceKind kind = EvidenceKind::Unknown;
  std::string reference;
  std::string summary;
};

struct DiagnosticFinding {
  std::string finding_id;
  CreativeDomain domain = CreativeDomain::AssetPipeline;
  std::string subsystem;
  std::string defect_code;
  std::string summary;
  Severity severity = Severity::Warning;
  std::vector<DiagnosticEvidence> evidence;
};

struct RepairProposal {
  std::string proposal_id;
  std::string finding_id;
  std::string target_artifact;
  std::string isolated_workspace;
  std::string baseline_revision;
  std::string proposed_revision;
  std::string rollback_revision;
  std::string rationale;
  RepairRisk risk = RepairRisk::High;
  RepairStage stage = RepairStage::Proposed;
  TestOutcome tests = TestOutcome::NotRun;
  bool isolated_only = true;
  bool explicit_user_approval = false;
  bool baseline_preserved = false;
  bool rollback_available = false;
};

[[nodiscard]] inline bool valid_finding(const DiagnosticFinding& f) noexcept {
  return !f.finding_id.empty() && !f.subsystem.empty() &&
         !f.defect_code.empty() && !f.summary.empty() &&
         !f.evidence.empty();
}

[[nodiscard]] inline bool valid_proposal(const RepairProposal& p) noexcept {
  return !p.proposal_id.empty() && !p.finding_id.empty() &&
         !p.target_artifact.empty() && !p.isolated_workspace.empty() &&
         !p.baseline_revision.empty() && !p.rationale.empty() &&
         p.isolated_only;
}

// Isolated edits may be tested without touching the user's production project.
// Promotion is a separate operation and requires explicit approval, passing
// tests, an unchanged baseline, and a usable rollback point.
[[nodiscard]] inline bool may_test_isolated(const RepairProposal& p) noexcept {
  return valid_proposal(p) &&
         (p.stage == RepairStage::Isolated || p.stage == RepairStage::Tested) &&
         p.isolated_only && p.baseline_preserved;
}

[[nodiscard]] inline bool may_promote(const RepairProposal& p) noexcept {
  return valid_proposal(p) && p.stage == RepairStage::AwaitingApproval &&
         p.tests == TestOutcome::Passed && p.explicit_user_approval &&
         p.baseline_preserved && p.rollback_available &&
         !p.proposed_revision.empty() && !p.rollback_revision.empty();
}

[[nodiscard]] inline bool may_rollback(const RepairProposal& p) noexcept {
  return p.stage == RepairStage::Promoted && p.rollback_available &&
         !p.rollback_revision.empty();
}

[[nodiscard]] inline bool can_transition(RepairStage from, RepairStage to) noexcept {
  switch (from) {
    case RepairStage::Detected: return to == RepairStage::Diagnosed || to == RepairStage::Rejected;
    case RepairStage::Diagnosed: return to == RepairStage::Proposed || to == RepairStage::Rejected;
    case RepairStage::Proposed: return to == RepairStage::Isolated || to == RepairStage::Rejected;
    case RepairStage::Isolated: return to == RepairStage::Tested || to == RepairStage::Rejected;
    case RepairStage::Tested:
      return to == RepairStage::AwaitingApproval || to == RepairStage::Isolated ||
             to == RepairStage::Rejected;
    case RepairStage::AwaitingApproval:
      return to == RepairStage::Promoted || to == RepairStage::Rejected;
    case RepairStage::Promoted: return to == RepairStage::RolledBack;
    case RepairStage::Rejected:
    case RepairStage::RolledBack: return false;
  }
  return false;
}

[[nodiscard]] inline bool transition(RepairProposal& p, RepairStage next) noexcept {
  if (!can_transition(p.stage, next)) return false;
  if (next == RepairStage::Isolated &&
      (!valid_proposal(p) || !p.baseline_preserved)) return false;
  if (next == RepairStage::Tested &&
      (!may_test_isolated(p) || p.tests == TestOutcome::NotRun)) return false;
  if (next == RepairStage::AwaitingApproval &&
      (p.tests != TestOutcome::Passed || !p.baseline_preserved ||
       p.proposed_revision.empty() || p.rollback_revision.empty() ||
       !p.rollback_available)) return false;
  if (next == RepairStage::Promoted && !may_promote(p)) return false;
  if (next == RepairStage::RolledBack && !may_rollback(p)) return false;
  p.stage = next;
  return true;
}

[[nodiscard]] inline std::string_view domain_name(CreativeDomain d) noexcept {
  switch (d) {
    case CreativeDomain::VideoFilm: return "video-film";
    case CreativeDomain::Game: return "game";
    case CreativeDomain::MusicAudio: return "music-audio";
    case CreativeDomain::StageEnvironment: return "stage-environment";
    case CreativeDomain::CharacterCreature: return "character-creature";
    case CreativeDomain::DimensionalWorkflow: return "dimensional-workflow";
    case CreativeDomain::AnimationMotion: return "animation-motion";
    case CreativeDomain::MaterialsLightingVfx: return "materials-lighting-vfx";
    case CreativeDomain::PhysicsSimulation: return "physics-simulation";
    case CreativeDomain::AssetPipeline: return "asset-pipeline";
  }
  return "asset-pipeline";
}

} // namespace mtb::ai::repair
