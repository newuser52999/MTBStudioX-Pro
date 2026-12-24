#include "creative_regression_comparison.hpp"
#include <cstdlib>
#include <iostream>
#include <limits>

using namespace mtb::ai::inspection;

namespace {
int failures = 0;
void check(bool condition, const char* message) {
  if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
MetricObservation observation(MetricId metric, double value, const char* unit,
                              const char* analyzer = "analyzer:v1") {
  return {metric, value, unit, 1000, EvidenceSource::Measured, analyzer, "evidence:measured"};
}
}

int main() {
  OutputDescriptor baseline{ArtifactKind::Audio, "asset:mix", "revision:1"};
  OutputDescriptor candidate{ArtifactKind::Audio, "asset:mix", "revision:2"};
  RegressionPolicy peak_policy{MetricId::AudioPeakDbfs, QualityDirection::LowerIsBetter,
                               0.1, 0.0, 0.0, "dBFS"};

  auto baseline_peak = observation(MetricId::AudioPeakDbfs, -1.0, "dBFS");
  auto improved_peak = observation(MetricId::AudioPeakDbfs, -2.0, "dBFS");
  check(compare_output(baseline, baseline_peak, candidate, improved_peak, peak_policy).status ==
            RegressionStatus::Improved,
        "Lower audio peak is an improvement under lower-is-better policy");

  auto regressed_peak = observation(MetricId::AudioPeakDbfs, 0.0, "dBFS");
  check(compare_output(baseline, baseline_peak, candidate, regressed_peak, peak_policy).status ==
            RegressionStatus::Regressed,
        "Higher audio peak is a regression under lower-is-better policy");

  auto tiny_change = observation(MetricId::AudioPeakDbfs, -0.95, "dBFS");
  check(compare_output(baseline, baseline_peak, candidate, tiny_change, peak_policy).status ==
            RegressionStatus::WithinTolerance,
        "Small change inside tolerance is not flagged as regression");

  RegressionPolicy ssim_policy{MetricId::ImageStructuralSimilarity,
      QualityDirection::HigherIsBetter, 0.001, 0.0, 0.0, "score"};
  OutputDescriptor image_a{ArtifactKind::Image, "asset:poster", "rev:a"};
  OutputDescriptor image_b{ArtifactKind::Image, "asset:poster", "rev:b"};
  check(compare_output(image_a,
      observation(MetricId::ImageStructuralSimilarity, 0.98, "score"),
      image_b,
      observation(MetricId::ImageStructuralSimilarity, 0.90, "score"),
      ssim_policy).status == RegressionStatus::Regressed,
      "Lower image similarity is a regression under higher-is-better policy");

  RegressionPolicy sync_policy{MetricId::VideoA_VSyncErrorMs,
      QualityDirection::CloserToTargetIsBetter, 0.5, 0.0, 0.0, "ms"};
  OutputDescriptor video_a{ArtifactKind::Video, "asset:film", "rev:a"};
  OutputDescriptor video_b{ArtifactKind::Video, "asset:film", "rev:b"};
  check(compare_output(video_a,
      observation(MetricId::VideoA_VSyncErrorMs, 2.0, "ms"),
      video_b,
      observation(MetricId::VideoA_VSyncErrorMs, 0.1, "ms"),
      sync_policy).status == RegressionStatus::Improved,
      "A/V sync closer to zero target is an improvement");

  auto estimated = improved_peak;
  estimated.source = EvidenceSource::Estimated;
  check(compare_output(baseline, baseline_peak, candidate, estimated, peak_policy).status ==
            RegressionStatus::Inconclusive,
        "Estimated candidate cannot establish a regression or improvement");

  auto other_analyzer = improved_peak;
  other_analyzer.analyzer_id = "analyzer:v2";
  check(compare_output(baseline, baseline_peak, candidate, other_analyzer, peak_policy).status ==
            RegressionStatus::Invalid,
        "Different analyzer versions are not compared as equivalent evidence");

  OutputDescriptor other_asset{ArtifactKind::Audio, "asset:other", "revision:2"};
  check(compare_output(baseline, baseline_peak, other_asset, improved_peak, peak_policy).status ==
            RegressionStatus::Invalid,
        "Different artifact identities cannot be compared");

  OutputDescriptor wrong_kind{ArtifactKind::Video, "asset:mix", "revision:2"};
  check(compare_output(baseline, baseline_peak, wrong_kind, improved_peak, peak_policy).status ==
            RegressionStatus::Invalid,
        "Different artifact kinds cannot be compared");

  auto invalid_policy = peak_policy;
  invalid_policy.absolute_tolerance = std::numeric_limits<double>::quiet_NaN();
  check(compare_output(baseline, baseline_peak, candidate, improved_peak, invalid_policy).status ==
            RegressionStatus::Invalid,
        "Non-finite tolerance is rejected");

  if (failures != 0) return EXIT_FAILURE;
  std::cout << "creative regression comparison tests passed\n";
  return EXIT_SUCCESS;
}
