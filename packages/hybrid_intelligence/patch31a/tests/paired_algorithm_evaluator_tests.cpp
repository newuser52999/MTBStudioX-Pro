#include "mtbx/hi/paired_algorithm_evaluator.hpp"
#include <iostream>
#include <string>
#include <vector>

using namespace mtbx::hi::evaluation;

namespace {
BenchmarkSeries make_series(std::string name,std::vector<double> samples,bool correct=true) {
    BenchmarkSeries s{};
    s.algorithm=std::move(name);
    s.version="1";
    s.workload="deterministic-pathfinding-256";
    s.platform="Windows-AMD-CPU";
    s.compiler="MSVC-C++20";
    s.metric="latency";
    s.unit="ms";
    s.direction=MetricDirection::LowerIsBetter;
    s.correctness_passed=correct;
    s.samples=std::move(samples);
    return s;
}
std::vector<std::string> ids(std::size_t count) {
    std::vector<std::string> result;
    for(std::size_t i=0;i<count;++i) result.push_back("block-"+std::to_string(i));
    return result;
}
}

int main() {
    const auto block_ids=ids(6);
    auto baseline=make_series("baseline",{100,100,100,100,100,100});
    auto faster=make_series("candidate",{90,90,90,90,90,90});
    auto result=compare_paired(baseline,faster,block_ids);
    if(result.decision!=PairedDecision::CandidateRecommended||
       result.confidence_low_percent<2.0||
       result.confidence_high_percent!=result.confidence_low_percent||
       result.achieved_confidence<0.95) return 1;

    auto no_gain=make_series("same",{100,100,100,100,100,100});
    result=compare_paired(baseline,no_gain,block_ids);
    if(result.decision!=PairedDecision::NoMaterialImprovement) return 2;

    auto mixed=make_series("mixed",{101,99,95,105,90,110});
    result=compare_paired(baseline,mixed,block_ids);
    if(result.decision!=PairedDecision::Inconclusive) return 3;

    auto wrong=make_series("wrong",{90,90,90,90,90,90},false);
    if(compare_paired(baseline,wrong,block_ids).decision!=PairedDecision::RejectCorrectness) return 4;

    auto mismatch=faster;
    mismatch.platform="Linux";
    if(compare_paired(baseline,mismatch,block_ids).decision!=PairedDecision::Incomparable) return 5;

    auto short_ids=ids(5);
    auto short_base=make_series("base",{100,100,100,100,100});
    auto short_candidate=make_series("candidate",{90,90,90,90,90});
    if(compare_paired(short_base,short_candidate,short_ids).decision!=PairedDecision::InsufficientPairs) return 6;

    auto duplicate_ids=block_ids;
    duplicate_ids[5]=duplicate_ids[0];
    if(compare_paired(baseline,faster,duplicate_ids).decision!=PairedDecision::Invalid) return 7;

    auto unequal=faster;
    unequal.samples.pop_back();
    if(compare_paired(baseline,unequal,block_ids).decision!=PairedDecision::Incomparable) return 8;

    auto zero=faster;
    zero.samples[0]=0.0;
    if(compare_paired(baseline,zero,block_ids).decision!=PairedDecision::Invalid) return 9;

    auto throughput_base=baseline;
    auto throughput_candidate=faster;
    throughput_base.metric=throughput_candidate.metric="throughput";
    throughput_base.unit=throughput_candidate.unit="items/s";
    throughput_base.direction=throughput_candidate.direction=MetricDirection::HigherIsBetter;
    throughput_base.samples={100,100,100,100,100,100};
    throughput_candidate.samples={110,110,110,110,110,110};
    if(compare_paired(throughput_base,throughput_candidate,block_ids).decision!=
       PairedDecision::CandidateRecommended) return 10;

    PairedOptions bad_options{};
    bad_options.confidence_level=0.5;
    if(compare_paired(baseline,faster,block_ids,bad_options).decision!=PairedDecision::Invalid) return 11;

    auto oversized_ids=ids(4097);
    auto oversized_base=make_series("base",std::vector<double>(4097,100.0));
    auto oversized_candidate=make_series("candidate",std::vector<double>(4097,90.0));
    if(compare_paired(oversized_base,oversized_candidate,oversized_ids).decision!=
       PairedDecision::InsufficientPairs) return 12;

    std::cout<<"paired_algorithm_evaluator_tests: 12 checks passed\n";
    return 0;
}
