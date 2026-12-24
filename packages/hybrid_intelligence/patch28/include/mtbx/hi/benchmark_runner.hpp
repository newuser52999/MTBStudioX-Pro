#pragma once
#include "mtbx/hi/algorithm_evaluator.hpp"
#include <chrono>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace mtbx::hi::benchmark {
struct Options {
    std::size_t warmup_iterations{3};
    std::size_t measured_iterations{15};
};
struct Result {
    evaluation::BenchmarkSeries series;
    std::size_t warmups_completed{0};
    bool completed{false};
    std::string reason;
};

// prepare() resets/constructs the workload outside the timed region.
// work() performs one operation and returns false on a correctness/runtime failure.
// validate() performs an independent correctness check after all measured samples.
// stop_requested() supports cooperative cancellation between iterations.
template<class Clock, class Prepare, class Work, class Validate, class Stop>
Result run(evaluation::BenchmarkSeries metadata, Options options,
           Prepare&& prepare, Work&& work, Validate&& validate,
           Stop&& stop_requested) {
    Result result{};
    result.series=std::move(metadata);
    result.series.samples.clear();
    result.series.correctness_passed=false;
    if(options.measured_iterations==0u) {
        result.reason="measured_iterations must be greater than zero";
        return result;
    }
    const auto invoke_once=[&]() -> bool {
        if(stop_requested()) { result.reason="cancelled"; return false; }
        prepare();
        const auto start=Clock::now();
        if(!work()) { result.reason="workload reported failure"; return false; }
        const auto finish=Clock::now();
        if(finish<start) { result.reason="clock moved backwards"; return false; }
        const auto elapsed=std::chrono::duration<double,std::nano>(finish-start).count();
        if(!(elapsed>=0.0)) { result.reason="invalid elapsed time"; return false; }
        result.series.samples.push_back(elapsed);
        return true;
    };
    for(std::size_t i=0;i<options.warmup_iterations;++i) {
        if(stop_requested()) { result.reason="cancelled during warm-up"; return result; }
        prepare();
        if(!work()) { result.reason="warm-up workload reported failure"; return result; }
        ++result.warmups_completed;
    }
    for(std::size_t i=0;i<options.measured_iterations;++i) {
        if(!invoke_once()) return result;
    }
    if(stop_requested()) { result.reason="cancelled before validation"; return result; }
    if(!validate()) { result.reason="independent correctness validation failed"; return result; }
    result.series.correctness_passed=true;
    result.completed=true;
    result.reason="benchmark completed";
    return result;
}
} // namespace mtbx::hi::benchmark
