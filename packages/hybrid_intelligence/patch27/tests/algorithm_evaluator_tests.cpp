#include "mtbx/hi/algorithm_evaluator.hpp"
#include <cmath>
#include <iostream>
#include <limits>
using namespace mtbx::hi::evaluation;
namespace {
BenchmarkSeries series(std::string name,std::vector<double> samples,bool correct=true) {
    BenchmarkSeries s{};
    s.algorithm=std::move(name); s.version="1"; s.workload="pathfinding-grid-256";
    s.platform="Windows-AMD-CPU"; s.compiler="MSVC-C++20"; s.metric="latency";
    s.unit="ms"; s.direction=MetricDirection::LowerIsBetter;
    s.correctness_passed=correct; s.samples=std::move(samples); return s;
}
}
int main() {
    const auto stats=summarize({5.0,1.0,3.0,2.0,4.0});
    if(!stats.valid||stats.sample_count!=5u||stats.mean!=3.0||stats.median!=3.0||stats.p95!=5.0) return 1;
    if(summarize({1.0,std::numeric_limits<double>::quiet_NaN()}).valid) return 2;
    auto base=series("baseline",{10,10,10,10,10});
    auto faster=series("candidate",{9,9,9,9,9});
    auto result=compare(base,faster);
    if(result.decision!=Decision::CandidateRecommended||std::abs(result.improvement_percent-11.111111)>0.001) return 3;
    auto wrong=series("candidate",{8,8,8,8,8},false);
    if(compare(base,wrong).decision!=Decision::RejectCorrectness) return 4;
    auto few=series("candidate",{8,8,8});
    if(compare(base,few).decision!=Decision::InsufficientSamples) return 5;
    auto mismatched=faster; mismatched.platform="Linux";
    if(compare(base,mismatched).decision!=Decision::Incomparable) return 6;
    auto same=series("candidate",{10,10,10,10,10});
    if(compare(base,same).decision!=Decision::NoMaterialImprovement) return 7;
    auto noisy=series("candidate",{1,20,1,20,1});
    if(compare(base,noisy).decision!=Decision::InsufficientSamples) return 8;
    EvaluationOptions invalid{}; invalid.minimum_improvement_percent=-1.0;
    if(compare(base,faster,invalid).decision!=Decision::Invalid) return 9;
    auto throughput_base=base,throughput_candidate=faster;
    throughput_base.metric=throughput_candidate.metric="throughput";
    throughput_base.unit=throughput_candidate.unit="items/s";
    throughput_base.direction=throughput_candidate.direction=MetricDirection::HigherIsBetter;
    throughput_base.samples={100,100,100,100,100};
    throughput_candidate.samples={110,110,110,110,110};
    if(compare(throughput_base,throughput_candidate).decision!=Decision::CandidateRecommended) return 10;
    std::cout<<"algorithm_evaluator_tests: 10 checks passed\n";
    auto zero_candidate=series("zero",{0,0,0,0,0});
    if(compare(base,zero_candidate).decision!=Decision::Incomparable) return 11;
    std::cout<<"algorithm_evaluator_tests: 11 checks passed\\n";
    return 0;
}
