#include "creative_output_inspection.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>
#include <vector>

using namespace mtb::ai::inspection;

namespace {
int failures = 0;
void check(bool condition, const char* message) {
  if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
MetricObservation measured(MetricId id, double value, const char* unit) {
  return {id, value, unit, 1024, EvidenceSource::Measured, "analyzer:test-v1", "evidence:run-001"};
}
}

int main() {
  OutputDescriptor audio{ArtifactKind::Audio, "asset:mixdown", "revision:42"};
  const MetricThreshold peak_limit{MetricId::AudioPeakDbfs, Comparison::AtMost,
                                   -1.0, -1.0, "dBFS"};
  auto clean_peak = measured(MetricId::AudioPeakDbfs, -3.0, "dBFS");
  const auto peak_pass = assess(audio, clean_peak, peak_limit);
  check(peak_pass.finding == Finding::Pass, "Measured audio peak below ceiling passes");
  auto clipped_peak = measured(MetricId::AudioPeakDbfs, 0.0, "dBFS");
  const auto peak_fail = assess(audio, clipped_peak, peak_limit);
  check(peak_fail.finding == Finding::Fail, "Measured audio peak above ceiling fails");

  auto estimated_peak = clean_peak;
  estimated_peak.source = EvidenceSource::Estimated;
  check(assess(audio, estimated_peak, peak_limit).finding == Finding::Inconclusive,
        "Estimated audio quality cannot pass a measured-output gate");

  auto wrong_unit = clean_peak;
  wrong_unit.unit = "LUFS";
  check(assess(audio, wrong_unit, peak_limit).finding == Finding::Invalid,
        "Mismatched measurement units are rejected");

  auto wrong_artifact_metric = measured(MetricId::VideoDroppedFrameRatio, 0.0, "ratio");
  check(assess(audio, wrong_artifact_metric,
               {MetricId::VideoDroppedFrameRatio, Comparison::AtMost, 0.0, 0.0, "ratio"})
            .finding == Finding::Invalid,
        "Video metrics cannot be attached to audio outputs");

  auto no_samples = clean_peak;
  no_samples.sample_count = 0;
  check(assess(audio, no_samples, peak_limit).finding == Finding::Invalid,
        "Evidence without analyzed samples is rejected");

  auto nan_metric = clean_peak;
  nan_metric.value = std::numeric_limits<double>::quiet_NaN();
  check(assess(audio, nan_metric, peak_limit).finding == Finding::Invalid,
        "Non-finite analyzer values are rejected");

  OutputDescriptor video{ArtifactKind::Video, "asset:render", "revision:8"};
  const auto dropped = assess(video,
      measured(MetricId::VideoDroppedFrameRatio, 0.02, "ratio"),
      {MetricId::VideoDroppedFrameRatio, Comparison::AtMost, 0.0, 0.001, "ratio"});
  check(dropped.finding == Finding::Fail, "Dropped-frame ratio threshold catches video defect");

  OutputDescriptor character{ArtifactKind::CharacterRig, "asset:hero", "revision:3"};
  const auto missing_bones = assess(character,
      measured(MetricId::RigMissingRequiredBoneCount, 1.0, "bones"),
      {MetricId::RigMissingRequiredBoneCount, Comparison::AtMost, 0.0, 0.0, "bones"});
  check(missing_bones.finding == Finding::Fail, "Character rig missing required bones fails");

  OutputDescriptor stage{ArtifactKind::Stage, "asset:level", "revision:12"};
  const auto unreachable = assess(stage,
      measured(MetricId::StageUnreachableRequiredNodeCount, 0.0, "nodes"),
      {MetricId::StageUnreachableRequiredNodeCount, Comparison::AtMost, 0.0, 0.0, "nodes"});
  check(unreachable.finding == Finding::Pass, "Stage navigation inspection can pass");

  check(summarize({peak_pass, dropped}) == OverallFinding::Fail,
        "Any measured failing output check fails the overall inspection");
  check(summarize({peak_pass, assess(audio, estimated_peak, peak_limit)}) ==
            OverallFinding::Inconclusive,
        "Mixed measured and estimated evidence cannot yield an overall pass");
  check(summarize({}) == OverallFinding::Inconclusive,
        "No inspection results never count as success");

  if (failures != 0) return EXIT_FAILURE;
  std::cout << "creative output inspection tests passed\n";
  return EXIT_SUCCESS;
}
