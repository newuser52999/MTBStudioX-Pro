#include "mtbx/hi/benchmark_orchestrator.hpp"
#include <atomic>
#include <cmath>
#include <iostream>
using namespace mtbx::hi::patch17;
namespace {
std::atomic<std::uint64_t> calls{0u};
std::uint64_t stable_work(std::uint64_t iterations, std::uint64_t seed) noexcept {
    calls.fetch_add(1u, std::memory_order_relaxed);
    std::uint64_t value = seed;
    for (std::uint64_t i = 0u; i < iterations; ++i) value = (value * 6364136223846793005ull) + 1u;
    return value;
}
std::uint64_t alternate_work(std::uint64_t iterations, std::uint64_t seed) noexcept {
    return stable_work(iterations, seed);
}
std::uint64_t wrong_work(std::uint64_t iterations, std::uint64_t seed) noexcept {
    return stable_work(iterations, seed) ^ 0x55u;
}
}
int main() {
    BenchmarkSpec spec{};
    spec.workload_id="racing-120hz"; spec.algorithm_id="physics/scalar";
    spec.iterations=1000u; spec.warmup_iterations=10u; spec.repetitions=5u; spec.work=&stable_work;
    calls.store(0u);
    const auto baseline=run(spec);
    if(baseline.status!=Status::Ok||baseline.nanoseconds_per_iteration.size()!=5u)return 1;
    if(calls.load()!=6u)return 2;
    if(baseline.median_ns_per_iteration<=0.0||baseline.coefficient_of_variation<0.0)return 3;
    auto candidate_spec=spec; candidate_spec.algorithm_id="physics/simd"; candidate_spec.backend=Backend::SimdCpu;
    candidate_spec.work=&alternate_work;
    const auto candidate=run(candidate_spec);
    if(candidate.status!=Status::Ok)return 4;
    const auto comparison=compare(baseline,candidate,1.0,1.0);
    if(comparison.status!=Status::Ok||!comparison.outputs_match)return 5;
    candidate_spec.work=&wrong_work;
    const auto wrong=run(candidate_spec);
    if(wrong.status!=Status::Ok)return 6;
    if(compare(baseline,wrong,1.0,1.0).outputs_match)return 7;
    candidate_spec.work=nullptr; candidate_spec.backend=Backend::AmdHipWave32;
    if(run(candidate_spec).status!=Status::MissingImplementation)return 8;
    candidate_spec.work=&alternate_work; candidate_spec.iterations=0u;
    if(run(candidate_spec).status!=Status::InvalidSpec)return 9;
    candidate_spec.iterations=1000u; candidate_spec.repetitions=2u;
    if(run(candidate_spec).status!=Status::InvalidSpec)return 10;
    candidate_spec.repetitions=101u;
    if(run(candidate_spec).status!=Status::InvalidSpec)return 11;
    candidate_spec.repetitions=5u; candidate_spec.work=&alternate_work;
    candidate_spec.workload_id.clear();
    if(run(candidate_spec).status!=Status::InvalidSpec)return 12;
    candidate_spec.workload_id="racing-120hz";
    auto incompatible=candidate; incompatible.iterations=999u;
    if(compare(baseline,incompatible).status!=Status::InvalidSpec)return 13;
    if(compare(baseline,candidate,0.5,0.05).status!=Status::InvalidSpec)return 14;
    auto unstable=candidate; unstable.coefficient_of_variation=0.50;
    if(compare(baseline,unstable,1.0,0.05).candidate_faster)return 15;
    std::cout<<"benchmark_orchestrator_tests: 15 checks passed\n"; return 0;
}
