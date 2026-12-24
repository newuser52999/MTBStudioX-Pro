#include "mtbx/hi/paired_algorithm_evaluator.hpp"
#include <algorithm>
#include <cmath>
#include <unordered_set>

namespace mtbx::hi::evaluation {
namespace {

bool same_context(const BenchmarkSeries& a,const BenchmarkSeries& b) {
    return !a.metric.empty()&&!a.unit.empty()&&!a.workload.empty()&&
        !a.platform.empty()&&!a.compiler.empty()&&
        a.metric==b.metric&&a.unit==b.unit&&a.workload==b.workload&&
        a.platform==b.platform&&a.compiler==b.compiler&&a.direction==b.direction;
}

double median_of_sorted(const std::vector<double>& values) {
    const std::size_t middle=values.size()/2u;
    if(values.size()%2u!=0u) return values[middle];
    return values[middle-1u]/2.0+values[middle]/2.0;
}

// Exact, distribution-free order-statistic interval for the population median.
// The coverage is 1 - 2*P(Binomial(n, 0.5) <= rank-1).
bool median_interval_rank(std::size_t n,double requested,long double& rank,
                          double& achieved) {
    const long double nn=static_cast<long double>(n);
    long double probability=std::exp(-nn*std::log(2.0L));
    long double cumulative=0.0L;
    rank=0.0L;
    achieved=0.0;
    for(std::size_t j=0;j<n;++j) {
        cumulative+=probability;
        const long double coverage=1.0L-2.0L*cumulative;
        if(coverage>=static_cast<long double>(requested)) {
            rank=static_cast<long double>(j+1u);
            achieved=static_cast<double>(coverage);
        } else {
            break;
        }
        const long double numerator=static_cast<long double>(n-j);
        const long double denominator=static_cast<long double>(j+1u);
        probability*=numerator/denominator;
    }
    return rank>0.0L;
}

} // namespace

PairedResult compare_paired(const BenchmarkSeries& baseline,
                            const BenchmarkSeries& candidate,
                            const std::vector<std::string>& block_ids,
                            PairedOptions options) {
    PairedResult result{};
    if(options.minimum_pairs<6u||options.minimum_pairs>4096u||
       !std::isfinite(options.minimum_improvement_percent)||
       options.minimum_improvement_percent<0.0||
       !std::isfinite(options.confidence_level)||
       options.confidence_level<0.80||options.confidence_level>0.99) {
        result.reason="invalid paired-evaluation options; require 6..4096 pairs and confidence 0.80..0.99";
        return result;
    }
    if(!same_context(baseline,candidate)) {
        result.decision=PairedDecision::Incomparable;
        result.reason="paired benchmark contexts, units, metric or direction differ";
        return result;
    }
    if(!baseline.correctness_passed||!candidate.correctness_passed) {
        result.decision=PairedDecision::RejectCorrectness;
        result.reason="both algorithms must pass independent correctness validation";
        return result;
    }
    if(baseline.samples.size()!=candidate.samples.size()||
       block_ids.size()!=baseline.samples.size()) {
        result.decision=PairedDecision::Incomparable;
        result.reason="baseline, candidate and matched block-id counts must be identical";
        return result;
    }
    result.pair_count=block_ids.size();
    if(result.pair_count<options.minimum_pairs||result.pair_count>4096u) {
        result.decision=PairedDecision::InsufficientPairs;
        result.reason="matched workload block count is outside the supported range";
        return result;
    }
    std::unordered_set<std::string> unique_ids;
    unique_ids.reserve(block_ids.size());
    std::vector<double> improvements;
    improvements.reserve(block_ids.size());
    for(std::size_t i=0;i<block_ids.size();++i) {
        if(block_ids[i].empty()||block_ids[i].size()>128u||
           !unique_ids.insert(block_ids[i]).second) {
            result.reason="matched workload block IDs must be non-empty, bounded and unique";
            return result;
        }
        const double before=baseline.samples[i];
        const double after=candidate.samples[i];
        if(!std::isfinite(before)||!std::isfinite(after)||before<=0.0||after<=0.0) {
            result.reason="paired measurements must be finite and greater than zero";
            return result;
        }
        const double ratio=baseline.direction==MetricDirection::LowerIsBetter
            ? before/after : after/before;
        const double improvement=(ratio-1.0)*100.0;
        if(!std::isfinite(improvement)) {
            result.reason="paired improvement exceeds supported numeric range";
            return result;
        }
        improvements.push_back(improvement);
    }
    std::sort(improvements.begin(),improvements.end());
    result.median_improvement_percent=median_of_sorted(improvements);
    long double rank=0.0L;
    if(!median_interval_rank(improvements.size(),options.confidence_level,
                             rank,result.achieved_confidence)) {
        result.decision=PairedDecision::InsufficientPairs;
        result.reason="sample count cannot support the requested exact median confidence level";
        return result;
    }
    const std::size_t lower_index=static_cast<std::size_t>(rank)-1u;
    const std::size_t upper_index=improvements.size()-static_cast<std::size_t>(rank);
    result.confidence_low_percent=improvements[lower_index];
    result.confidence_high_percent=improvements[upper_index];
    result.confidence_level=options.confidence_level;

    if(result.confidence_low_percent>=options.minimum_improvement_percent) {
        result.decision=PairedDecision::CandidateRecommended;
        result.reason="lower confidence bound clears the material-improvement threshold";
    } else if(result.confidence_high_percent<options.minimum_improvement_percent) {
        result.decision=PairedDecision::NoMaterialImprovement;
        result.reason="upper confidence bound is below the material-improvement threshold";
    } else {
        result.decision=PairedDecision::Inconclusive;
        result.reason="confidence interval overlaps the material-improvement threshold";
    }
    return result;
}

const char* paired_decision_name(PairedDecision decision) noexcept {
    switch(decision) {
        case PairedDecision::Invalid:return "Invalid";
        case PairedDecision::RejectCorrectness:return "RejectCorrectness";
        case PairedDecision::Incomparable:return "Incomparable";
        case PairedDecision::InsufficientPairs:return "InsufficientPairs";
        case PairedDecision::NoMaterialImprovement:return "NoMaterialImprovement";
        case PairedDecision::Inconclusive:return "Inconclusive";
        case PairedDecision::CandidateRecommended:return "CandidateRecommended";
    }
    return "Invalid";
}

} // namespace mtbx::hi::evaluation
