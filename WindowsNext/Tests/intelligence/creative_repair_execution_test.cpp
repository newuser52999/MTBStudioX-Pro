#include "creative_repair_execution.hpp"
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
  RepairRecommendation recommendation;
  recommendation.candidate_id = "repair:stage-nav-01";
  recommendation.status = RecommendationStatus::Recommended;

  RepairExecutionPlan plan;
  plan.plan_id = "plan:001";
  plan.candidate_id = recommendation.candidate_id;
  plan.finding_id = "finding:stage-nav";
  plan.baseline_revision = "revision:baseline";
  plan.isolated_workspace_id = "workspace:scratch-001";
  plan.expected_target_id = "stage:level-01";
  plan.operations.push_back({RepairOperationKind::RunDomainValidator,
                             "Stages/level01/stage.json",
                             "revision:baseline", "revision:candidate"});
  plan.operations.push_back({RepairOperationKind::RegeneratePreview,
                             "Stages/level01/preview.png",
                             "revision:candidate", "revision:preview"});
  check(valid_execution_plan(plan), "Accept bounded offline isolated repair plan");
  check(may_start_execution(recommendation, plan),
        "Recommended candidate may start in isolated workspace");

  auto not_recommended = recommendation;
  not_recommended.status = RecommendationStatus::InsufficientEvidence;
  check(!may_start_execution(not_recommended, plan),
        "Insufficient-evidence candidate cannot execute");

  auto unsafe = plan;
  unsafe.network_allowed = true;
  check(!valid_execution_plan(unsafe), "Reject network-enabled repair execution");
  unsafe = plan;
  unsafe.production_write_allowed = true;
  check(!valid_execution_plan(unsafe), "Reject direct production writes");
  unsafe = plan;
  unsafe.baseline_read_only = false;
  check(!valid_execution_plan(unsafe), "Require immutable baseline");

  unsafe = plan;
  unsafe.operations[0].relative_target = "../outside/project";
  check(!valid_execution_plan(unsafe), "Reject parent-directory traversal");
  unsafe = plan;
  unsafe.operations[0].relative_target = "/absolute/path";
  check(!valid_execution_plan(unsafe), "Reject absolute target paths");
  unsafe = plan;
  unsafe.operations[0].relative_target = "C:/outside/path";
  check(!valid_execution_plan(unsafe), "Reject drive-qualified paths");
  unsafe = plan;
  unsafe.operations[0].relative_target = "safe//empty-segment";
  check(!valid_execution_plan(unsafe), "Reject empty path segments");
  unsafe = plan;
  unsafe.operations[0].kind = static_cast<RepairOperationKind>(255);
  check(!valid_execution_plan(unsafe), "Reject unknown operation kinds");

  ExecutionReceipt receipt;
  receipt.plan_id = plan.plan_id;
  receipt.candidate_id = plan.candidate_id;
  receipt.baseline_revision = plan.baseline_revision;
  receipt.staged_revision = "revision:candidate";
  receipt.state = ExecutionState::Completed;
  receipt.input_bytes = 1024;
  receipt.output_bytes = 2048;
  receipt.elapsed_ms = 1000;
  receipt.baseline_unchanged = true;
  receipt.isolated_workspace_used = true;
  check(valid_receipt(plan, receipt), "Accept complete in-budget isolated execution receipt");

  auto exceeded = receipt;
  exceeded.output_bytes = plan.budget.max_output_bytes + 1;
  check(!valid_receipt(plan, exceeded), "Reject output exceeding byte budget");
  exceeded = receipt;
  exceeded.elapsed_ms = plan.budget.max_wall_time_ms + 1;
  check(!valid_receipt(plan, exceeded), "Reject execution exceeding time budget");
  exceeded = receipt;
  exceeded.baseline_unchanged = false;
  check(!valid_receipt(plan, exceeded), "Reject execution that modified baseline");
  exceeded = receipt;
  exceeded.isolated_workspace_used = false;
  check(!valid_receipt(plan, exceeded), "Reject execution outside isolated workspace");

  RepairVerification verification;
  verification.plan_id = plan.plan_id;
  verification.candidate_id = plan.candidate_id;
  verification.baseline_revision = plan.baseline_revision;
  verification.staged_revision = receipt.staged_revision;
  verification.tests = VerificationState::Passed;
  verification.output_quality = inspection::OverallFinding::Pass;
  verification.regression = inspection::RegressionStatus::Improved;
  verification.target_identity_matches = true;
  verification.baseline_unchanged = true;
  verification.rollback_available = true;
  verification.evidence_reference = "evidence:verify-001";
  check(ready_for_user_approval(plan, receipt, verification),
        "Only fully verified candidate reaches user approval gate");

  verification.tests = VerificationState::Inconclusive;
  check(!ready_for_user_approval(plan, receipt, verification),
        "Inconclusive tests cannot reach approval");
  verification.tests = VerificationState::Passed;
  verification.output_quality = inspection::OverallFinding::Inconclusive;
  check(!ready_for_user_approval(plan, receipt, verification),
        "Inconclusive output inspection cannot reach approval");
  verification.output_quality = inspection::OverallFinding::Pass;
  verification.regression = inspection::RegressionStatus::Regressed;
  check(!ready_for_user_approval(plan, receipt, verification),
        "Regressed output cannot reach approval");
  verification.regression = inspection::RegressionStatus::WithinTolerance;
  verification.rollback_available = false;
  check(!ready_for_user_approval(plan, receipt, verification),
        "Approval gate requires rollback");
  verification.rollback_available = true;
  verification.baseline_unchanged = false;
  check(!ready_for_user_approval(plan, receipt, verification),
        "Approval gate requires unchanged baseline");

  if (failures != 0) return EXIT_FAILURE;
  std::cout << "creative repair execution tests passed\n";
  return EXIT_SUCCESS;
}
