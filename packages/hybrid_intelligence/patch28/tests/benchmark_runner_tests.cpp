#include "mtbx/hi/benchmark_runner.hpp"
#include <chrono>
#include <cstddef>
#include <iostream>

struct FakeClock {
    using rep=long long;
    using period=std::nano;
    using duration=std::chrono::nanoseconds;
    using time_point=std::chrono::time_point<FakeClock>;
    static constexpr bool is_steady=true;
    static time_point now() noexcept { current+=100; return time_point(duration(current)); }
    inline static rep current=0;
};
int main() {
    using namespace mtbx::hi;
    evaluation::BenchmarkSeries meta{};
    meta.algorithm="test"; meta.version="1"; meta.workload="fixed"; meta.platform="test";
    meta.compiler="test"; meta.metric="latency"; meta.unit="ns";
    meta.direction=evaluation::MetricDirection::LowerIsBetter;
    int prepared=0, worked=0;
    auto ok=benchmark::run<FakeClock>(meta,{2,5},
        [&]{++prepared;},[&]{++worked;return true;},[]{return true;},[]{return false;});
    if(!ok.completed||!ok.series.correctness_passed||ok.warmups_completed!=2u||
       ok.series.samples.size()!=5u||prepared!=7||worked!=7) return 1;
    for(const double sample:ok.series.samples) if(sample!=100.0) return 2;

    auto failed_work=benchmark::run<FakeClock>(meta,{0,3},
        []{},[]{return false;},[]{return true;},[]{return false;});
    if(failed_work.completed||failed_work.series.correctness_passed||
       failed_work.reason!="workload reported failure") return 3;

    auto failed_validation=benchmark::run<FakeClock>(meta,{0,2},
        []{},[]{return true;},[]{return false;},[]{return false;});
    if(failed_validation.completed||failed_validation.series.correctness_passed||
       failed_validation.series.samples.size()!=2u) return 4;

    int checks=0;
    auto cancelled=benchmark::run<FakeClock>(meta,{0,4},
        []{},[]{return true;},[]{return true;},[&]{return ++checks==2;});
    if(cancelled.completed||cancelled.reason!="cancelled"||
       cancelled.series.samples.size()!=1u) return 5;

    auto zero_samples=benchmark::run<FakeClock>(meta,{0,0},
        []{},[]{return true;},[]{return true;},[]{return false;});
    if(zero_samples.completed||zero_samples.reason!="measured_iterations must be greater than zero") return 6;

    std::cout<<"benchmark_runner_tests: 6 checks passed\n";
    return 0;
}
