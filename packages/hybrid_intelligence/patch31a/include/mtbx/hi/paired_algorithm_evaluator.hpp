#pragma once
#include "mtbx/hi/algorithm_evaluator.hpp"
#include <cstddef>
#include <string>
#include <vector>

namespace mtbx::hi::evaluation {

enum class PairedDecision {
    Invalid, RejectCorrectness, Incomparable, InsufficientPairs,
    NoMaterialImprovement, Inconclusive, CandidateRecommended
};

struct PairedOptions {
    std::size_t minimum_pairs{6};
    double minimum_improvement_percent{2.0};
    double confidence_level{0.95};
};

struct PairedResult {
    PairedDecision decision{PairedDecision::Invalid};
    std::string reason;
    std::size_t pair_count{0};
    double median_improvement_percent{0.0};
    double confidence_low_percent{0.0};
    double confidence_high_percent{0.0};
    double confidence_level{0.0};
    double achieved_confidence{0.0};
};

[[nodiscard]] PairedResult compare_paired(
    const BenchmarkSeries& baseline,
    const BenchmarkSeries& candidate,
    const std::vector<std::string>& block_ids,
    PairedOptions options = {});

[[nodiscard]] const char* paired_decision_name(PairedDecision decision) noexcept;

} // namespace mtbx::hi::evaluation
