#pragma once
#include "mtbx/hi/knowledge_snapshot.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::hi::knowledge {
struct DedupLimits {
 std::size_t maximum_entries{250000u};
 std::size_t maximum_tokens{20000u};
 std::size_t maximum_token_bytes{128u};
 double near_duplicate_threshold{0.82};
};
struct DuplicateMatch {
 std::size_t entry_index{0};
 std::string entry_id;
 std::string sha256;
 double similarity{0.0};
 bool exact{false};
};
struct DedupResult {
 bool valid_input{false};
 std::string candidate_sha256;
 std::vector<DuplicateMatch> matches;
 std::string message;
};
// SHA-256 is a content identity, not proof of authorship or trust.
[[nodiscard]] std::string sha256_hex(const std::string& bytes);
[[nodiscard]] DedupResult find_duplicates(const std::vector<Entry>& entries,
 const Entry& candidate,DedupLimits limits = {});
struct BenchmarkObservation {
 std::string algorithm_id;
 std::string workload_id;
 std::string metric_id;
 double value{0.0};
 std::uint64_t sample_count{0};
 bool higher_is_better{false};
 bool correctness_passed{false};
 bool licence_approved{false};
 std::string evidence_ref;
};
struct AlgorithmComparison {
 std::string algorithm_a;
 std::string algorithm_b;
 std::string workload_id;
 std::string metric_id;
 std::uint64_t samples_a{0};
 std::uint64_t samples_b{0};
 double mean_a{0.0};
 double mean_b{0.0};
 std::string outcome;
 bool evidence_eligible{false};
 std::string explanation;
};
struct ComparisonLimits {
 std::uint64_t minimum_samples{3u};
 std::size_t maximum_observations{100000u};
};
[[nodiscard]] std::vector<AlgorithmComparison> compare_algorithms(
 const std::vector<BenchmarkObservation>& observations,
 const std::string& algorithm_a,const std::string& algorithm_b,
 ComparisonLimits limits = {});
}
