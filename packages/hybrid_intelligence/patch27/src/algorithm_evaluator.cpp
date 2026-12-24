#include "mtbx/hi/algorithm_evaluator.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace mtbx::hi::evaluation {
Summary summarize(const std::vector<double>& samples) {
    if(samples.empty()) return {false,"no benchmark samples",0u,0.0,0.0,0.0,0.0,0.0};
    std::vector<double> sorted=samples;
    for(const double value:sorted) {
        if(!std::isfinite(value)||value<0.0)
            return {false,"samples must be finite and non-negative",0u,0.0,0.0,0.0,0.0,0.0};
    }
    std::sort(sorted.begin(),sorted.end());
    long double sum=0.0L;
    for(const double value:sorted) sum+=static_cast<long double>(value);
    const long double mean=sum/static_cast<long double>(sorted.size());
    long double squared=0.0L;
    for(const double value:sorted) {
        const long double delta=static_cast<long double>(value)-mean;
        squared+=delta*delta;
    }
    const long double variance=squared/static_cast<long double>(sorted.size());
    const double mean_value=static_cast<double>(mean);
    const double sd=std::sqrt(static_cast<double>(variance));
    if(!std::isfinite(mean_value)||!std::isfinite(sd))
        return {false,"sample statistics exceed supported numeric range",0u,0.0,0.0,0.0,0.0,0.0};
    const std::size_t mid=sorted.size()/2u;
    const double median=sorted.size()%2u==0u
        ? sorted[mid-1u]/2.0+sorted[mid]/2.0 : sorted[mid];
    const std::size_t p95_index=static_cast<std::size_t>(
        std::ceil(0.95*static_cast<double>(sorted.size())))-1u;
    const double cv=mean_value>0.0?sd/mean_value:(sd==0.0?0.0:
        std::numeric_limits<double>::infinity());
    return {true,"summary calculated",sorted.size(),mean_value,median,
            sorted[p95_index],sd,cv};
}
EvaluationResult compare(const BenchmarkSeries& baseline,const BenchmarkSeries& candidate,
                         EvaluationOptions options) {
    EvaluationResult out{};
    if(options.minimum_samples==0u||!std::isfinite(options.minimum_improvement_percent)||
       !std::isfinite(options.maximum_candidate_cv)||options.minimum_improvement_percent<0.0||
       options.maximum_candidate_cv<0.0) {
        out.reason="invalid evaluation options"; return out;
    }
    if(baseline.metric.empty()||baseline.unit.empty()||baseline.workload.empty()||
       baseline.platform.empty()||baseline.compiler.empty()||
       baseline.metric!=candidate.metric||baseline.unit!=candidate.unit||
       baseline.workload!=candidate.workload||baseline.platform!=candidate.platform||
       baseline.compiler!=candidate.compiler||baseline.direction!=candidate.direction) {
        out.decision=Decision::Incomparable;
        out.reason="benchmark contexts, units, metric or direction differ"; return out;
    }
    if(!baseline.correctness_passed||!candidate.correctness_passed) {
        out.decision=Decision::RejectCorrectness;
        out.reason="both implementations must pass the same correctness gate"; return out;
    }
    out.baseline=summarize(baseline.samples);
    out.candidate=summarize(candidate.samples);
    if(!out.baseline.valid||!out.candidate.valid) {
        out.reason=!out.baseline.valid?out.baseline.reason:out.candidate.reason; return out;
    }
    if(out.baseline.sample_count<options.minimum_samples||
       out.candidate.sample_count<options.minimum_samples) {
        out.decision=Decision::InsufficientSamples;
        out.reason="insufficient repeated measurements"; return out;
    }
    if(out.baseline.median<=0.0||out.candidate.median<=0.0) {
        out.decision=Decision::Incomparable;
        out.reason="baseline and candidate medians must be greater than zero for relative comparison"; return out;
    }
    if(out.candidate.coefficient_of_variation>options.maximum_candidate_cv) {
        out.decision=Decision::InsufficientSamples;
        out.reason="candidate measurement variance exceeds configured limit"; return out;
    }
    const double ratio=baseline.direction==MetricDirection::LowerIsBetter
        ? out.baseline.median/out.candidate.median
        : out.candidate.median/out.baseline.median;
    out.improvement_percent=(ratio-1.0)*100.0;
    if(out.improvement_percent>=options.minimum_improvement_percent) {
        out.decision=Decision::CandidateRecommended;
        out.reason="candidate meets correctness, repeatability and improvement gates";
    } else {
        out.decision=Decision::NoMaterialImprovement;
        out.reason="candidate does not meet the configured material improvement threshold";
    }
    return out;
}
const char* decision_name(Decision decision) noexcept {
    switch(decision) {
        case Decision::Invalid:return "Invalid";
        case Decision::RejectCorrectness:return "RejectCorrectness";
        case Decision::InsufficientSamples:return "InsufficientSamples";
        case Decision::Incomparable:return "Incomparable";
        case Decision::NoMaterialImprovement:return "NoMaterialImprovement";
        case Decision::CandidateRecommended:return "CandidateRecommended";
    }
    return "Invalid";
}
} // namespace mtbx::hi::evaluation
