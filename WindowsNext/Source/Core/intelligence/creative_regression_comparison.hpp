#pragma once
// MTBStudioX Pro — Creative output regression comparison.
// C++20, standard library only. Compares compatible, measured inspections;
// modality-specific analyzers remain responsible for producing observations.
#include "creative_output_inspection.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>

namespace mtb::ai::inspection {

enum class QualityDirection : std::uint8_t {
  LowerIsBetter, HigherIsBetter, CloserToTargetIsBetter
};
enum class RegressionStatus : std::uint8_t {
  Improved, WithinTolerance, Regressed, Inconclusive, Invalid
};

struct RegressionPolicy {
  MetricId metric = MetricId::ImageNonFinitePixels;
  QualityDirection direction = QualityDirection::LowerIsBetter;
  double absolute_tolerance = 0.0;
  double relative_tolerance = 0.0;
  double target_value = 0.0;
  std::string unit;
};

struct RegressionAssessment {
  MetricId metric = MetricId::ImageNonFinitePixels;
  RegressionStatus status = RegressionStatus::Invalid;
  double baseline_value = 0.0;
  double candidate_value = 0.0;
  double allowed_delta = 0.0;
  std::string explanation;
};

[[nodiscard]] inline bool valid_regression_policy(const RegressionPolicy& p) noexcept {
  return static_cast<unsigned>(p.metric) <= static_cast<unsigned>(MetricId::EffectParticleNanCount) &&
         static_cast<unsigned>(p.direction) <=
             static_cast<unsigned>(QualityDirection::CloserToTargetIsBetter) &&
         std::isfinite(p.absolute_tolerance) && p.absolute_tolerance >= 0.0 &&
         std::isfinite(p.relative_tolerance) && p.relative_tolerance >= 0.0 &&
         std::isfinite(p.target_value) && !p.unit.empty();
}

[[nodiscard]] inline RegressionAssessment compare_output(
    const OutputDescriptor& baseline_descriptor,
    const MetricObservation& baseline,
    const OutputDescriptor& candidate_descriptor,
    const MetricObservation& candidate,
    const RegressionPolicy& policy) {
  RegressionAssessment result;
  result.metric = policy.metric;
  result.baseline_value = baseline.value;
  result.candidate_value = candidate.value;
  result.explanation = "Incompatible or invalid comparison evidence.";

  if (!valid_regression_policy(policy) ||
      !valid_descriptor(baseline_descriptor) ||
      !valid_descriptor(candidate_descriptor) ||
      baseline_descriptor.kind != candidate_descriptor.kind ||
      baseline_descriptor.artifact_id != candidate_descriptor.artifact_id ||
      baseline_descriptor.revision == candidate_descriptor.revision ||
      baseline.metric != policy.metric || candidate.metric != policy.metric ||
      baseline.unit != policy.unit || candidate.unit != policy.unit ||
      baseline.analyzer_id != candidate.analyzer_id ||
      !valid_observation(baseline_descriptor, baseline) ||
      !valid_observation(candidate_descriptor, candidate)) {
    return result;
  }

  const auto measured = [](EvidenceSource source) {
    return source == EvidenceSource::Measured ||
           source == EvidenceSource::IndependentlyReproduced;
  };
  if (!measured(baseline.source) || !measured(candidate.source)) {
    result.status = RegressionStatus::Inconclusive;
    result.explanation = "Both revisions require measured or independently reproduced evidence.";
    return result;
  }

  const double scale = std::max(std::abs(baseline.value), std::abs(candidate.value));
  result.allowed_delta = std::max(policy.absolute_tolerance,
                                  policy.relative_tolerance * scale);
  if (!std::isfinite(result.allowed_delta)) {
    result.status = RegressionStatus::Invalid;
    result.explanation = "Tolerance calculation overflowed.";
    return result;
  }

  double signed_improvement = 0.0;
  switch (policy.direction) {
    case QualityDirection::LowerIsBetter:
      signed_improvement = baseline.value - candidate.value;
      break;
    case QualityDirection::HigherIsBetter:
      signed_improvement = candidate.value - baseline.value;
      break;
    case QualityDirection::CloserToTargetIsBetter:
      signed_improvement = std::abs(baseline.value - policy.target_value) -
                           std::abs(candidate.value - policy.target_value);
      break;
  }

  if (signed_improvement > result.allowed_delta) {
    result.status = RegressionStatus::Improved;
    result.explanation = "Candidate improved beyond the configured tolerance.";
  } else if (signed_improvement < -result.allowed_delta) {
    result.status = RegressionStatus::Regressed;
    result.explanation = "Candidate degraded beyond the configured tolerance.";
  } else {
    result.status = RegressionStatus::WithinTolerance;
    result.explanation = "Candidate change is within the configured tolerance.";
  }
  return result;
}

} // namespace mtb::ai::inspection
