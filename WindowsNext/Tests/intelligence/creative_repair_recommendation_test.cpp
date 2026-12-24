#include "creative_repair_recommendation.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace mtb::ai::repair;

namespace {
int failures = 0;
void check(bool condition, const char* message) {
  if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
RepairCandidate candidate(const char* id) {
  RepairCandidate c;
  c.candidate_id = id;
  c.finding_id = "finding:stage-collision";
  c.target_artifact = "stage:level-01";
  c.rationale = "Replace invalid collision proxy and rerun navigation checks.";
  c.knowledge_reference = "knowledge:collision-repair-12";
  c.tested_revision = "revision:tested-4";
  c.evidence = RecommendationEvidence::PreviouslyPassed;
  c.risk = RecommendationRisk::Low;
  c.expected_quality_gain = 0.8;
  c.expected_performance_gain = 0.2;
  c.expected_memory_delta_mb = 32.0;
  c.target_compatible = true;
  c.isolated = true;
  c.rollback_available = true;
  return c;
}
}

int main() {
  RecommendationPolicy policy;
  policy.maximum_risk = RecommendationRisk::Medium;
  policy.require_target_compatibility = true;
  policy.require_rollback = true;
  policy.minimum_quality_gain = 0.1;
  policy.maximum_memory_increase_mb = 128.0;

  auto good = candidate("repair:known-good");
  const auto accepted = evaluate_candidate(good, policy);
  check(accepted.status == RecommendationStatus::Recommended && accepted.score > 0.0,
        "Previously passing compatible isolated candidate is recommended");

  auto estimate = good;
  estimate.candidate_id = "repair:estimated";
  estimate.evidence = RecommendationEvidence::Estimated;
  check(evaluate_candidate(estimate, policy).status ==
            RecommendationStatus::InsufficientEvidence,
        "Estimated candidate cannot be ranked as a proven repair");

  auto incompatible = good;
  incompatible.candidate_id = "repair:wrong-device";
  incompatible.target_compatible = false;
  check(evaluate_candidate(incompatible, policy).status ==
            RecommendationStatus::RejectedInvalid,
        "Reject candidate incompatible with target hardware");

  auto no_rollback = good;
  no_rollback.candidate_id = "repair:no-rollback";
  no_rollback.rollback_available = false;
  check(evaluate_candidate(no_rollback, policy).status ==
            RecommendationStatus::RejectedInvalid,
        "Reject candidate without required rollback");

  auto regression = good;
  regression.candidate_id = "repair:known-regression";
  regression.known_regression = true;
  check(evaluate_candidate(regression, policy).status ==
            RecommendationStatus::RejectedInvalid,
        "Reject candidate with known regression");

  auto too_much_memory = good;
  too_much_memory.candidate_id = "repair:memory-heavy";
  too_much_memory.expected_memory_delta_mb = 256.0;
  check(evaluate_candidate(too_much_memory, policy).status ==
            RecommendationStatus::RejectedInvalid,
        "Reject candidate exceeding memory budget");

  auto high_risk = good;
  high_risk.candidate_id = "repair:high-risk";
  high_risk.risk = RecommendationRisk::High;
  check(evaluate_candidate(high_risk, policy).status ==
            RecommendationStatus::RejectedInvalid,
        "Reject candidate above configured risk ceiling");

  auto unisolated = good;
  unisolated.candidate_id = "repair:not-isolated";
  unisolated.isolated = false;
  check(evaluate_candidate(unisolated, policy).status ==
            RecommendationStatus::RejectedInvalid,
        "Reject candidate that is not isolated");

  auto invalid = good;
  invalid.candidate_id = "repair:nan";
  invalid.expected_quality_gain = std::numeric_limits<double>::quiet_NaN();
  check(evaluate_candidate(invalid, policy).status ==
            RecommendationStatus::RejectedInvalid,
        "Reject non-finite candidate metrics");

  auto stronger = good;
  stronger.candidate_id = "repair:independent";
  stronger.evidence = RecommendationEvidence::IndependentlyReproduced;
  stronger.expected_quality_gain = 0.95;
  auto wrong_finding = good;
  wrong_finding.candidate_id = "repair:other-finding";
  wrong_finding.finding_id = "finding:audio-clipping";
  const auto ranked = rank_candidates(
      {estimate, good, stronger, wrong_finding, regression}, policy,
      "finding:stage-collision");
  check(ranked.size() == 4, "Rank only candidates for requested finding");
  check(ranked[0].candidate_id == "repair:independent" &&
        ranked[0].status == RecommendationStatus::Recommended,
        "Rank independently reproduced better candidate first");
  check(ranked[1].candidate_id == "repair:known-good",
        "Rank previously passing candidate after stronger evidence");
  check(ranked[2].status == RecommendationStatus::InsufficientEvidence,
        "Keep insufficient-evidence candidate visible but not recommended");
  check(ranked[3].status == RecommendationStatus::RejectedInvalid,
        "Rejected candidate remains visible with policy explanation");

  if (failures != 0) return EXIT_FAILURE;
  std::cout << "creative repair recommendation tests passed\n";
  return EXIT_SUCCESS;
}
