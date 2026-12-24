#include "creative_repair_contract.hpp"
#include <cstdlib>
#include <iostream>

using namespace mtb::ai::repair;

namespace {
int failures = 0;
void check(bool condition, const char* message) {
  if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
}

int main() {
  DiagnosticFinding finding;
  finding.finding_id = "finding:audio-click";
  finding.domain = CreativeDomain::MusicAudio;
  finding.subsystem = "audio-render";
  finding.defect_code = "AUDIO_CLICK";
  finding.summary = "Unexpected transient detected in rendered audio.";
  finding.severity = Severity::Error;
  finding.evidence.push_back({EvidenceKind::AudioAnalysis, "analysis:001",
                              "Transient at sample window 4096."});
  check(valid_finding(finding), "Accept complete diagnostic finding");
  auto invalid_finding = finding;
  invalid_finding.evidence.clear();
  check(!valid_finding(invalid_finding), "Reject finding without evidence");

  RepairProposal p;
  p.proposal_id = "repair:audio-click-01";
  p.finding_id = finding.finding_id;
  p.target_artifact = "project/audio/mix.wav";
  p.isolated_workspace = "scratch/repair-audio-click";
  p.baseline_revision = "baseline:abc123";
  p.proposed_revision = "candidate:def456";
  p.rollback_revision = "baseline:abc123";
  p.rationale = "Isolate transient source and rerender affected region.";
  p.risk = RepairRisk::Medium;
  p.isolated_only = true;
  p.baseline_preserved = true;
  p.rollback_available = true;
  check(valid_proposal(p), "Accept isolated repair proposal with baseline and rollback");
  check(!may_promote(p), "Never promote an untested proposal");
  check(transition(p, RepairStage::Isolated), "Move proposal into isolated workspace");
  p.tests = TestOutcome::Failed;
  check(transition(p, RepairStage::Tested), "Record failed isolated test outcome");
  check(!transition(p, RepairStage::AwaitingApproval),
        "Failed repair cannot advance to approval");
  check(transition(p, RepairStage::Isolated), "Return failed candidate to isolated repair");
  p.tests = TestOutcome::Passed;
  check(transition(p, RepairStage::Tested), "Accept passing isolated tests");
  check(transition(p, RepairStage::AwaitingApproval),
        "Passing repair waits for explicit approval");
  check(!may_promote(p), "Do not promote without user approval");
  p.explicit_user_approval = true;
  check(may_promote(p), "Permit promotion only after explicit approval");
  check(transition(p, RepairStage::Promoted), "Promote approved tested repair");
  check(may_rollback(p), "Keep rollback available after promotion");
  check(transition(p, RepairStage::RolledBack), "Allow rollback of promoted repair");
  check(!transition(p, RepairStage::Promoted), "Do not allow invalid terminal transition");

  RepairProposal unsafe = p;
  unsafe.stage = RepairStage::AwaitingApproval;
  unsafe.explicit_user_approval = true;
  unsafe.tests = TestOutcome::Passed;
  unsafe.baseline_preserved = false;
  check(!may_promote(unsafe), "Reject promotion if original baseline was not preserved");
  unsafe.baseline_preserved = true;
  unsafe.rollback_available = false;
  check(!may_promote(unsafe), "Reject promotion without rollback availability");

  check(domain_name(CreativeDomain::DimensionalWorkflow) == "dimensional-workflow",
        "Expose dimensional workflow domain");
  check(domain_name(CreativeDomain::CharacterCreature) == "character-creature",
        "Expose character generator domain");
  check(domain_name(CreativeDomain::StageEnvironment) == "stage-environment",
        "Expose stage generator domain");

  if (failures != 0) return EXIT_FAILURE;
  std::cout << "creative repair contract tests passed\n";
  return EXIT_SUCCESS;
}
