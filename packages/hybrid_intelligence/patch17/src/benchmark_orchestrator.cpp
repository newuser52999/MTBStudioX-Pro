#include "mtbx/hi/benchmark_orchestrator.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <limits>
namespace mtbx::hi::patch17 {
namespace {
constexpr std::uint64_t kMaxIterations = 1000000000u;
constexpr std::size_t kMaxRepetitions = 100u;
double median(std::vector<double> values) {
    std::sort(values.begin(), values.end());
    const std::size_t middle = values.size() / 2u;
    if ((values.size() % 2u) != 0u) return values[middle];
    return (values[middle - 1u] + values[middle]) * 0.5;
}
}
Result run(const BenchmarkSpec& spec) {
    Result result{};
    result.backend = spec.backend;
    result.workload_id = spec.workload_id;
    result.algorithm_id = spec.algorithm_id;
    result.iterations = spec.iterations;
    if (spec.workload_id.empty() || spec.workload_id.size() > 256u ||
        spec.algorithm_id.empty() || spec.algorithm_id.size() > 256u ||
        spec.iterations == 0u || spec.iterations > kMaxIterations ||
        spec.warmup_iterations > kMaxIterations ||
        spec.repetitions < 3u || spec.repetitions > kMaxRepetitions) {
        result.explanation = "invalid workload, algorithm, iteration, warmup or repetition setting";
        return result;
    }
    if (spec.work == nullptr) {
        result.status = Status::MissingImplementation;
        result.explanation = "backend implementation is unavailable; no synthetic timing is reported";
        return result;
    }
    if (spec.warmup_iterations > 0u) {
        static_cast<void>(spec.work(spec.warmup_iterations, spec.seed));
    }
    result.nanoseconds_per_iteration.reserve(spec.repetitions);
    for (std::size_t repeat = 0u; repeat < spec.repetitions; ++repeat) {
        const auto start = std::chrono::steady_clock::now();
        const std::uint64_t checksum = spec.work(spec.iterations, spec.seed);
        const auto stop = std::chrono::steady_clock::now();
        const std::chrono::duration<double, std::nano> elapsed = stop - start;
        const double ns_per_iteration = elapsed.count() / static_cast<double>(spec.iterations);
        if (!std::isfinite(ns_per_iteration) || ns_per_iteration <= 0.0) {
            result.explanation = "timer produced an invalid or zero-duration sample";
            return result;
        }
        if (repeat == 0u) result.checksum = checksum;
        else if (checksum != result.checksum) {
            result.status = Status::ChecksumMismatch;
            result.explanation = "repeated runs produced different output checksums";
            return result;
        }
        result.nanoseconds_per_iteration.push_back(ns_per_iteration);
    }
    double sum = 0.0;
    for (const double sample : result.nanoseconds_per_iteration) sum += sample;
    result.mean_ns_per_iteration = sum / static_cast<double>(result.nanoseconds_per_iteration.size());
    double squared_deviation = 0.0;
    for (const double sample : result.nanoseconds_per_iteration) {
        const double delta = sample - result.mean_ns_per_iteration;
        squared_deviation += delta * delta;
    }
    result.standard_deviation_ns = std::sqrt(
        squared_deviation / static_cast<double>(result.nanoseconds_per_iteration.size() - 1u));
    result.coefficient_of_variation = result.mean_ns_per_iteration > 0.0
        ? result.standard_deviation_ns / result.mean_ns_per_iteration : 0.0;
    result.median_ns_per_iteration = median(result.nanoseconds_per_iteration);
    result.status = Status::Ok;
    result.explanation = "measured with steady_clock; warmup excluded; repeated samples retained";
    return result;
}
Comparison compare(const Result& baseline, const Result& candidate,
                   double required_speedup, double maximum_coefficient_of_variation) {
    Comparison result{};
    result.required_speedup = required_speedup;
    result.maximum_coefficient_of_variation = maximum_coefficient_of_variation;
    if (baseline.status != Status::Ok || candidate.status != Status::Ok ||
        baseline.workload_id.empty() || baseline.workload_id != candidate.workload_id ||
        baseline.iterations != candidate.iterations ||
        !std::isfinite(required_speedup) || required_speedup < 1.0 ||
        !std::isfinite(maximum_coefficient_of_variation) ||
        maximum_coefficient_of_variation < 0.0 ||
        baseline.median_ns_per_iteration <= 0.0 || candidate.median_ns_per_iteration <= 0.0) {
        result.explanation = "comparison inputs are invalid, incomplete or use different workloads";
        return result;
    }
    result.outputs_match = baseline.checksum == candidate.checksum;
    result.speedup = baseline.median_ns_per_iteration / candidate.median_ns_per_iteration;
    const bool stable = baseline.coefficient_of_variation <= maximum_coefficient_of_variation &&
                        candidate.coefficient_of_variation <= maximum_coefficient_of_variation;
    result.candidate_faster = result.outputs_match && stable && result.speedup >= required_speedup;
    result.status = Status::Ok;
    result.explanation = !result.outputs_match
        ? "output checksums differ; performance comparison is not valid"
        : (!stable ? "sample variation exceeds the configured stability threshold"
                   : (result.candidate_faster ? "equivalent output and measured speedup threshold achieved"
                                              : "candidate did not meet the required speedup"));
    return result;
}
} // namespace mtbx::hi::patch17
