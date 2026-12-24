#pragma once
// MTBStudioX Pro — Evidence-based creative output inspection.
// C++20, standard library only. This defines inspection evidence and threshold
// evaluation; modality-specific decoders/analyzers are supplied by adapters.
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace mtb::ai::inspection {

enum class ArtifactKind : std::uint8_t {
  Image, Video, Audio, Mesh, CharacterRig, Animation, Stage, GameBuild, Effect
};
enum class MetricId : std::uint8_t {
  ImageNonFinitePixels, ImageClippedPixelRatio, ImageStructuralSimilarity,
  VideoDroppedFrameRatio, VideoTimestampDiscontinuities, VideoA_VSyncErrorMs,
  AudioClippedSampleCount, AudioPeakDbfs, AudioLoudnessLufs,
  MeshNonFiniteVertexCount, MeshDegenerateTriangleRatio, MeshOpenBoundaryCount,
  RigMissingRequiredBoneCount, RigUnweightedVertexCount,
  AnimationNonFiniteTransformCount, AnimationFootSlideDistance,
  StageUnreachableRequiredNodeCount, StageCollisionMismatchCount,
  GameCrashCount, GameFrameTimeP99Ms, EffectMissingShaderCount,
  EffectParticleNanCount
};
enum class EvidenceSource : std::uint8_t {
  Measured, IndependentlyReproduced, Estimated, Simulated, Unknown
};
enum class Comparison : std::uint8_t { AtMost, AtLeast, WithinInclusive };
enum class Finding : std::uint8_t { Pass, Fail, Inconclusive, Invalid };

struct OutputDescriptor {
  ArtifactKind kind = ArtifactKind::Image;
  std::string artifact_id;
  std::string revision;
};

struct MetricObservation {
  MetricId metric = MetricId::ImageNonFinitePixels;
  double value = 0.0;
  std::string unit;
  std::uint64_t sample_count = 0;
  EvidenceSource source = EvidenceSource::Unknown;
  std::string analyzer_id;
  std::string evidence_reference;
};

struct MetricThreshold {
  MetricId metric = MetricId::ImageNonFinitePixels;
  Comparison comparison = Comparison::AtMost;
  double lower_bound = 0.0;
  double upper_bound = 0.0;
  std::string unit;
};

struct MetricAssessment {
  MetricId metric = MetricId::ImageNonFinitePixels;
  Finding finding = Finding::Invalid;
  double observed = 0.0;
  std::string unit;
  std::string explanation;
};

enum class OverallFinding : std::uint8_t { Pass, Fail, Inconclusive, Invalid };

[[nodiscard]] inline bool metric_applies(ArtifactKind artifact, MetricId metric) noexcept {
  switch (metric) {
    case MetricId::ImageNonFinitePixels:
    case MetricId::ImageClippedPixelRatio:
    case MetricId::ImageStructuralSimilarity:
      return artifact == ArtifactKind::Image;
    case MetricId::VideoDroppedFrameRatio:
    case MetricId::VideoTimestampDiscontinuities:
    case MetricId::VideoA_VSyncErrorMs:
      return artifact == ArtifactKind::Video;
    case MetricId::AudioClippedSampleCount:
    case MetricId::AudioPeakDbfs:
    case MetricId::AudioLoudnessLufs:
      return artifact == ArtifactKind::Audio;
    case MetricId::MeshNonFiniteVertexCount:
    case MetricId::MeshDegenerateTriangleRatio:
    case MetricId::MeshOpenBoundaryCount:
      return artifact == ArtifactKind::Mesh || artifact == ArtifactKind::CharacterRig ||
             artifact == ArtifactKind::Stage;
    case MetricId::RigMissingRequiredBoneCount:
    case MetricId::RigUnweightedVertexCount:
      return artifact == ArtifactKind::CharacterRig;
    case MetricId::AnimationNonFiniteTransformCount:
    case MetricId::AnimationFootSlideDistance:
      return artifact == ArtifactKind::Animation;
    case MetricId::StageUnreachableRequiredNodeCount:
    case MetricId::StageCollisionMismatchCount:
      return artifact == ArtifactKind::Stage;
    case MetricId::GameCrashCount:
    case MetricId::GameFrameTimeP99Ms:
      return artifact == ArtifactKind::GameBuild;
    case MetricId::EffectMissingShaderCount:
    case MetricId::EffectParticleNanCount:
      return artifact == ArtifactKind::Effect;
  }
  return false;
}

[[nodiscard]] inline bool valid_descriptor(const OutputDescriptor& d) noexcept {
  return !d.artifact_id.empty() && !d.revision.empty() &&
         static_cast<unsigned>(d.kind) <= static_cast<unsigned>(ArtifactKind::Effect);
}

[[nodiscard]] inline bool valid_observation(const OutputDescriptor& d,
                                             const MetricObservation& o) noexcept {
  return valid_descriptor(d) && metric_applies(d.kind, o.metric) &&
         std::isfinite(o.value) && !o.unit.empty() && o.sample_count > 0 &&
         !o.analyzer_id.empty() && !o.evidence_reference.empty() &&
         static_cast<unsigned>(o.source) <= static_cast<unsigned>(EvidenceSource::Unknown);
}

[[nodiscard]] inline bool valid_threshold(const MetricThreshold& t) noexcept {
  if (static_cast<unsigned>(t.metric) > static_cast<unsigned>(MetricId::EffectParticleNanCount) ||
      static_cast<unsigned>(t.comparison) > static_cast<unsigned>(Comparison::WithinInclusive) ||
      !std::isfinite(t.lower_bound) || !std::isfinite(t.upper_bound) || t.unit.empty())
    return false;
  if (t.comparison == Comparison::WithinInclusive)
    return t.lower_bound <= t.upper_bound;
  return true;
}

[[nodiscard]] inline MetricAssessment assess(const OutputDescriptor& d,
                                               const MetricObservation& o,
                                               const MetricThreshold& t) {
  MetricAssessment result{o.metric, Finding::Invalid, o.value, o.unit, "Invalid or mismatched inspection evidence."};
  if (!valid_observation(d, o) || !valid_threshold(t) || o.metric != t.metric ||
      o.unit != t.unit) return result;

  if (o.source != EvidenceSource::Measured &&
      o.source != EvidenceSource::IndependentlyReproduced) {
    result.finding = Finding::Inconclusive;
    result.explanation = "Non-measured evidence cannot establish output quality.";
    return result;
  }

  bool passed = false;
  switch (t.comparison) {
    case Comparison::AtMost: passed = o.value <= t.upper_bound; break;
    case Comparison::AtLeast: passed = o.value >= t.lower_bound; break;
    case Comparison::WithinInclusive:
      passed = o.value >= t.lower_bound && o.value <= t.upper_bound;
      break;
  }
  result.finding = passed ? Finding::Pass : Finding::Fail;
  result.explanation = passed ? "Measured output is within the configured threshold."
                              : "Measured output violates the configured threshold.";
  return result;
}

[[nodiscard]] inline OverallFinding summarize(const std::vector<MetricAssessment>& results) noexcept {
  if (results.empty()) return OverallFinding::Inconclusive;
  bool inconclusive = false;
  for (const auto& r : results) {
    if (r.finding == Finding::Invalid) return OverallFinding::Invalid;
    if (r.finding == Finding::Fail) return OverallFinding::Fail;
    if (r.finding == Finding::Inconclusive) inconclusive = true;
  }
  return inconclusive ? OverallFinding::Inconclusive : OverallFinding::Pass;
}

} // namespace mtb::ai::inspection
