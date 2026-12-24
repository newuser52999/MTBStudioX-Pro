#pragma once
// MTBStudioX Pro — Sandboxed repair execution and verification contract.
// C++20, standard library only. Defines an adapter contract; it does not execute
// commands, access files, mutate projects, or promote production changes.
#include "creative_repair_contract.hpp"
#include "creative_repair_recommendation.hpp"
#include "creative_regression_comparison.hpp"
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::ai::repair {

enum class RepairOperationKind : std::uint8_t {
  ReplaceGeneratedAsset, RewriteProjectMetadata, RebuildDerivedCache,
  RegeneratePreview, RunDomainValidator, RunRegressionSuite
};

enum class ExecutionState : std::uint8_t {
  Draft, PreflightAccepted, Running, Completed, Failed, Cancelled
};

enum class VerificationState : std::uint8_t {
  NotRun, Passed, Failed, Inconclusive, Invalid
};

struct RepairOperation {
  RepairOperationKind kind = RepairOperationKind::RunDomainValidator;
  // Relative project path only; adapters must resolve it under the isolated root.
  std::string relative_target;
  std::string input_revision;
  std::string output_revision;
};

struct ExecutionBudget {
  std::uint32_t max_operations = 32;
  std::uint64_t max_input_bytes = 256ULL * 1024ULL * 1024ULL;
  std::uint64_t max_output_bytes = 512ULL * 1024ULL * 1024ULL;
  std::uint32_t max_wall_time_ms = 120000;
};

struct RepairExecutionPlan {
  std::string plan_id;
  std::string candidate_id;
  std::string finding_id;
  std::string baseline_revision;
  std::string isolated_workspace_id;
  std::string expected_target_id;
  std::vector<RepairOperation> operations;
  ExecutionBudget budget;
  bool baseline_read_only = true;
  bool network_allowed = false;
  bool production_write_allowed = false;
};

struct ExecutionReceipt {
  std::string plan_id;
  std::string candidate_id;
  std::string baseline_revision;
  std::string staged_revision;
  ExecutionState state = ExecutionState::Draft;
  std::uint64_t input_bytes = 0;
  std::uint64_t output_bytes = 0;
  std::uint32_t elapsed_ms = 0;
  bool baseline_unchanged = false;
  bool isolated_workspace_used = false;
};

struct RepairVerification {
  std::string plan_id;
  std::string candidate_id;
  std::string baseline_revision;
  std::string staged_revision;
  VerificationState tests = VerificationState::NotRun;
  inspection::OverallFinding output_quality = inspection::OverallFinding::Inconclusive;
  inspection::RegressionStatus regression = inspection::RegressionStatus::Invalid;
  bool target_identity_matches = false;
  bool baseline_unchanged = false;
  bool rollback_available = false;
  std::string evidence_reference;
};

[[nodiscard]] inline bool safe_relative_target(const std::string& path) noexcept {
  if (path.empty() || path.front() == '/' || path.front() == '\\' ||
      path.find(':') != std::string::npos || path.find('\\') != std::string::npos)
    return false;
  std::size_t start = 0;
  while (start <= path.size()) {
    const auto end = path.find('/', start);
    const auto length = (end == std::string::npos ? path.size() : end) - start;
    if (length == 0) return false;
    const auto segment = path.substr(start, length);
    if (segment == "." || segment == "..") return false;
    if (end == std::string::npos) break;
    start = end + 1;
  }
  return true;
}

[[nodiscard]] inline bool valid_budget(const ExecutionBudget& b) noexcept {
  return b.max_operations > 0 && b.max_operations <= 256 &&
         b.max_input_bytes > 0 && b.max_input_bytes <= 8ULL * 1024ULL * 1024ULL * 1024ULL &&
         b.max_output_bytes > 0 && b.max_output_bytes <= 16ULL * 1024ULL * 1024ULL * 1024ULL &&
         b.max_wall_time_ms >= 100 && b.max_wall_time_ms <= 3600000;
}

[[nodiscard]] inline bool valid_execution_plan(const RepairExecutionPlan& p) noexcept {
  if (p.plan_id.empty() || p.candidate_id.empty() || p.finding_id.empty() ||
      p.baseline_revision.empty() || p.isolated_workspace_id.empty() ||
      p.expected_target_id.empty() || p.operations.empty() ||
      p.operations.size() > p.budget.max_operations || !valid_budget(p.budget) ||
      !p.baseline_read_only || p.network_allowed || p.production_write_allowed)
    return false;

  for (const auto& op : p.operations) {
    if (static_cast<unsigned>(op.kind) >
            static_cast<unsigned>(RepairOperationKind::RunRegressionSuite) ||
        !safe_relative_target(op.relative_target) ||
        op.input_revision.empty() || op.output_revision.empty())
      return false;
  }
  return true;
}

// An adapter may start only a recommended candidate in a bounded, offline,
// isolated workspace. The adapter must implement cancellation and enforce the
// byte/time budgets; this predicate is the common preflight gate.
[[nodiscard]] inline bool may_start_execution(
    const RepairRecommendation& recommendation,
    const RepairExecutionPlan& plan) noexcept {
  return recommendation.status == RecommendationStatus::Recommended &&
         recommendation.candidate_id == plan.candidate_id &&
         valid_execution_plan(plan);
}

[[nodiscard]] inline bool valid_receipt(const RepairExecutionPlan& plan,
                                         const ExecutionReceipt& receipt) noexcept {
  return valid_execution_plan(plan) &&
         receipt.plan_id == plan.plan_id &&
         receipt.candidate_id == plan.candidate_id &&
         receipt.baseline_revision == plan.baseline_revision &&
         !receipt.staged_revision.empty() &&
         receipt.state == ExecutionState::Completed &&
         receipt.input_bytes <= plan.budget.max_input_bytes &&
         receipt.output_bytes <= plan.budget.max_output_bytes &&
         receipt.elapsed_ms <= plan.budget.max_wall_time_ms &&
         receipt.baseline_unchanged && receipt.isolated_workspace_used;
}

[[nodiscard]] inline bool ready_for_user_approval(
    const RepairExecutionPlan& plan,
    const ExecutionReceipt& receipt,
    const RepairVerification& verification) noexcept {
  return valid_receipt(plan, receipt) &&
         verification.plan_id == plan.plan_id &&
         verification.candidate_id == plan.candidate_id &&
         verification.baseline_revision == plan.baseline_revision &&
         verification.staged_revision == receipt.staged_revision &&
         verification.tests == VerificationState::Passed &&
         verification.output_quality == inspection::OverallFinding::Pass &&
         (verification.regression == inspection::RegressionStatus::Improved ||
          verification.regression == inspection::RegressionStatus::WithinTolerance) &&
         verification.target_identity_matches &&
         verification.baseline_unchanged &&
         verification.rollback_available &&
         !verification.evidence_reference.empty();
}

} // namespace mtb::ai::repair
