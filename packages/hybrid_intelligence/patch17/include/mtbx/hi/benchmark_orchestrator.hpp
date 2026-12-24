#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace mtbx::hi::patch17 {
enum class Backend : std::uint8_t { ScalarCpu=0, SimdCpu, AmdHipWave32, AmdHipWave64 };
enum class Status : std::uint8_t { Ok=0, InvalidSpec, MissingImplementation, ChecksumMismatch };
using WorkFunction = std::uint64_t (*)(std::uint64_t iterations, std::uint64_t seed) noexcept;
struct BenchmarkSpec {
    std::string workload_id;
    std::string algorithm_id;
    Backend backend{Backend::ScalarCpu};
    std::uint64_t iterations{100000u};
    std::uint64_t warmup_iterations{10000u};
    std::uint64_t seed{1u};
    std::size_t repetitions{ 9u };
    WorkFunction work{nullptr};
};
struct Result {
    Status status{Status::InvalidSpec};
    Backend backend{Backend::ScalarCpu};
    std::string workload_id;
    std::string algorithm_id;
    std::uint64_t iterations{0u};
    std::uint64_t checksum{0u};
    std::vector<double> nanoseconds_per_iteration;
    double median_ns_per_iteration{0.0};
    double mean_ns_per_iteration{0.0};
    double standard_deviation_ns{0.0};
    double coefficient_of_variation{0.0};
    std::string explanation;
};
struct Comparison {
    Status status{Status::InvalidSpec};
    bool outputs_match{false};
    bool candidate_faster{false};
    double speedup{0.0};
    double required_speedup{1.0};
    double maximum_coefficient_of_variation{0.05};
    std::string explanation;
};
[[nodiscard]] Result run(const BenchmarkSpec& spec);
[[nodiscard]] Comparison compare(const Result& baseline, const Result& candidate,
                                 double required_speedup = 1.0,
                                 double maximum_coefficient_of_variation = 0.05);
} // namespace mtbx::hi::patch17
