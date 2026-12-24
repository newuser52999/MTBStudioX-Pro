#pragma once
#include <cstddef>
#include <string>
#include <vector>

namespace mtbx::hi::evaluation {
enum class MetricDirection { LowerIsBetter, HigherIsBetter };
enum class Decision { Invalid, RejectCorrectness, InsufficientSamples, Incomparable,
                      NoMaterialImprovement, CandidateRecommended };
struct BenchmarkSeries {
    std::string algorithm;
    std::string version;
    std::string workload;
    std::string platform;
    std::string compiler;
    std::string metric;
    std::string unit;
    MetricDirection direction{MetricDirection::LowerIsBetter};
    bool correctness_passed{false};
    std::vector<double> samples;
};
struct Summary {
    bool valid{false};
    std::string reason;
    std::size_t sample_count{0};
    double mean{0.0};
    double median{0.0};
    double p95{0.0};
    double standard_deviation{0.0};
    double coefficient_of_variation{0.0};
};
struct EvaluationOptions {
    std::size_t minimum_samples{5};
    double minimum_improvement_percent{2.0};
    double maximum_candidate_cv{0.25};
};
struct EvaluationResult {
    Decision decision{Decision::Invalid};
    std::string reason;
    Summary baseline;
    Summary candidate;
    double improvement_percent{0.0};
};
[[nodiscard]] Summary summarize(const std::vector<double>& samples);
[[nodiscard]] EvaluationResult compare(const BenchmarkSeries& baseline,
                                       const BenchmarkSeries& candidate,
                                       EvaluationOptions options = {});
[[nodiscard]] const char* decision_name(Decision decision) noexcept;
} // namespace mtbx::hi::evaluation
