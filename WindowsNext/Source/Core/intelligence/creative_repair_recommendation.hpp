#pragma once
// MTBStudioX Pro — Evidence-ranked creative repair recommendations.
// C++20, standard library only. Ranks proposals; it does not execute or promote
// repairs. Production promotion remains governed by creative_repair_contract.hpp.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::ai::repair {

enum class RecommendationEvidence : std::uint8_t {
  Unknown, Estimated, Simulated, PreviouslyPassed, IndependentlyReproduced
};
enum class RecommendationRisk : std::uint8_t { Low, Medium, High, Destructive };
enum class RecommendationStatus : std::uint8_t {
  Recommended, CandidateOnly, InsufficientEvidence, RejectedInvalid
};

struct RepairCandidate {
  std::string candidate_id;
  std::string finding_id;
  std::string target_artifact;
  std::string rationale;
  std::string knowledge_reference;
  std::string tested_revision;
  RecommendationEvidence evidence = RecommendationEvidence::Unknown;
  RecommendationRisk risk = RecommendationRisk::High;
  double expected_quality_gain = 0.0;
  double expected_performance_gain = 0.0;
  double expected_memory_delta_mb = 0.0;
  bool target_compatible = false;
  bool isolated = true;
  bool rollback_available = false;
  bool known_regression = false;
};

struct RecommendationPolicy {
  RecommendationRisk maximum_risk = RecommendationRisk::Medium;
  bool require_target_compatibility = true;
  bool require_rollback = true;
  double minimum_quality_gain = 0.0;
  double maximum_memory_increase_mb = 512.0;
};

struct RepairRecommendation {
  std::string candidate_id;
  RecommendationStatus status = RecommendationStatus::RejectedInvalid;
  double score = 0.0;
  std::string explanation;
};

[[nodiscard]] inline bool valid_candidate(const RepairCandidate& c) noexcept {
  return !c.candidate_id.empty() && !c.finding_id.empty() &&
         !c.target_artifact.empty() && !c.rationale.empty() &&
         std::isfinite(c.expected_quality_gain) &&
         std::isfinite(c.expected_performance_gain) &&
         std::isfinite(c.expected_memory_delta_mb) &&
         static_cast<unsigned>(c.evidence) <=
             static_cast<unsigned>(RecommendationEvidence::IndependentlyReproduced) &&
         static_cast<unsigned>(c.risk) <=
             static_cast<unsigned>(RecommendationRisk::Destructive);
}

[[nodiscard]] inline bool valid_policy(const RecommendationPolicy& p) noexcept {
  return static_cast<unsigned>(p.maximum_risk) <=
             static_cast<unsigned>(RecommendationRisk::Destructive) &&
         std::isfinite(p.minimum_quality_gain) &&
         std::isfinite(p.maximum_memory_increase_mb) &&
         p.maximum_memory_increase_mb >= 0.0;
}

[[nodiscard]] inline RepairRecommendation evaluate_candidate(
    const RepairCandidate& c, const RecommendationPolicy& p) {
  RepairRecommendation result;
  result.candidate_id = c.candidate_id;
  if (!valid_candidate(c) || !valid_policy(p)) {
    result.explanation = "Candidate or recommendation policy is invalid.";
    return result;
  }
  if (c.known_regression || !c.isolated ||
      static_cast<unsigned>(c.risk) > static_cast<unsigned>(p.maximum_risk) ||
      (p.require_target_compatibility && !c.target_compatible) ||
      (p.require_rollback && !c.rollback_available) ||
      c.expected_quality_gain < p.minimum_quality_gain ||
      c.expected_memory_delta_mb > p.maximum_memory_increase_mb) {
    result.status = RecommendationStatus::RejectedInvalid;
    result.explanation = "Candidate violates compatibility, risk, rollback, quality, memory or regression policy.";
    return result;
  }

  if (c.evidence == RecommendationEvidence::Unknown ||
      c.evidence == RecommendationEvidence::Estimated ||
      c.evidence == RecommendationEvidence::Simulated) {
    result.status = RecommendationStatus::InsufficientEvidence;
    result.explanation = "Candidate lacks a previously passing or independently reproduced repair result.";
    return result;
  }

  const double evidence_weight =
      c.evidence == RecommendationEvidence::IndependentlyReproduced ? 1.0 : 0.75;
  const double risk_penalty =
      static_cast<double>(static_cast<unsigned>(c.risk)) * 0.15;
  const double memory_penalty =
      std::max(0.0, c.expected_memory_delta_mb) /
      std::max(1.0, p.maximum_memory_increase_mb) * 0.15;
  result.score = std::clamp(
      0.55 + c.expected_quality_gain * 0.20 +
      c.expected_performance_gain * 0.10 + evidence_weight * 0.15 -
      risk_penalty - memory_penalty, 0.0, 1.0);
  result.status = RecommendationStatus::Recommended;
  result.explanation = "Evidence-backed isolated candidate satisfies the configured repair policy; approval is still required.";
  return result;
}

[[nodiscard]] inline std::vector<RepairRecommendation> rank_candidates(
    const std::vector<RepairCandidate>& candidates,
    const RecommendationPolicy& policy,
    const std::string& finding_id) {
  std::vector<RepairRecommendation> ranked;
  if (!valid_policy(policy) || finding_id.empty()) return ranked;
  for (const auto& candidate : candidates) {
    if (candidate.finding_id != finding_id) continue;
    ranked.push_back(evaluate_candidate(candidate, policy));
  }
  std::stable_sort(ranked.begin(), ranked.end(),
      [](const RepairRecommendation& a, const RepairRecommendation& b) {
        const bool ar = a.status == RecommendationStatus::Recommended;
        const bool br = b.status == RecommendationStatus::Recommended;
        if (ar != br) return ar;
        if (a.score != b.score) return a.score > b.score;
        return a.candidate_id < b.candidate_id;
      });
  return ranked;
}

} // namespace mtb::ai::repair
