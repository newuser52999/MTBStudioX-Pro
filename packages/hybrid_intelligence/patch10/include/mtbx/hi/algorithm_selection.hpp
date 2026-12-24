#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::hi::patch10 {
enum class Metric : std::uint8_t { Quality=0, Latency, Memory, Stability, Portability, Energy, Count };
inline constexpr std::size_t kMetricCount=static_cast<std::size_t>(Metric::Count);
struct MetricScore { Metric metric{Metric::Quality}; double utility{0.0}; double weight{0.0}; bool required{false}; };
struct AlgorithmEvidence {
 std::string algorithm_id, version, workload_id, evidence_digest;
 std::vector<MetricScore> metrics;
 bool regression_passed{false};
 bool evidence_verified{false};
};
struct SelectionPolicy { std::string workload_id; double minimum_score{0.0}; double minimum_stability{0.0}; std::vector<Metric> required_metrics; };
enum class SelectionStatus : std::uint8_t { Eligible=0, RejectedIdentity, RejectedWorkload, RejectedEvidence, RejectedRegression, RejectedMetric, RejectedStability, BelowMinimumScore };
struct Evaluation { SelectionStatus status{SelectionStatus::RejectedIdentity}; double score{0.0}; std::string reason; [[nodiscard]] bool eligible() const noexcept { return status==SelectionStatus::Eligible; } };
struct RankedCandidate { std::string algorithm_id; double score{0.0}; bool pareto_optimal{false}; };
[[nodiscard]] Evaluation evaluate(const AlgorithmEvidence&,const SelectionPolicy&) noexcept;
[[nodiscard]] bool dominates(const AlgorithmEvidence&,const AlgorithmEvidence&) noexcept;
[[nodiscard]] std::vector<RankedCandidate> rank(const std::vector<AlgorithmEvidence>&,const SelectionPolicy&);
} // namespace mtbx::hi::patch10
