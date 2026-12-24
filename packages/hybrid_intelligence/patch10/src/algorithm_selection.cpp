#include "mtbx/hi/algorithm_selection.hpp"
#include <algorithm>
#include <array>
#include <cmath>
namespace mtbx::hi::patch10 {
namespace {
constexpr double kEpsilon=1.0e-12;
const MetricScore* find_metric(const AlgorithmEvidence& a,Metric m) noexcept {
 const auto it=std::find_if(a.metrics.begin(),a.metrics.end(),[m](const MetricScore& x){return x.metric==m;});
 return it==a.metrics.end()?nullptr:&*it;
}
bool valid_metrics(const AlgorithmEvidence& a) noexcept {
 std::array<bool,kMetricCount> seen{};
 for(const auto& m:a.metrics){const auto i=static_cast<std::size_t>(m.metric);
  if(i>=kMetricCount||seen[i]||!std::isfinite(m.utility)||!std::isfinite(m.weight)||m.utility<0.0||m.utility>1.0||m.weight<0.0)return false;
  seen[i]=true;
 }
 return true;
}
}
Evaluation evaluate(const AlgorithmEvidence& a,const SelectionPolicy& p) noexcept {
 if(!std::isfinite(p.minimum_score)||!std::isfinite(p.minimum_stability)||p.minimum_score<0.0||p.minimum_score>1.0||p.minimum_stability<0.0||p.minimum_stability>1.0)return {SelectionStatus::RejectedMetric,0.0,"policy thresholds must be finite values in [0,1]"};
 if(a.algorithm_id.empty()||a.version.empty())return {SelectionStatus::RejectedIdentity,0.0,"algorithm identity/version missing"};
 if(a.workload_id.empty()||a.workload_id!=p.workload_id)return {SelectionStatus::RejectedWorkload,0.0,"evidence workload does not match requested workload"};
 if(!a.evidence_verified||a.evidence_digest.empty())return {SelectionStatus::RejectedEvidence,0.0,"verified evidence digest required"};
 if(!a.regression_passed)return {SelectionStatus::RejectedRegression,0.0,"regression suite has not passed"};
 if(!valid_metrics(a))return {SelectionStatus::RejectedMetric,0.0,"invalid, duplicate or out-of-range metric"};
 for(const auto required:p.required_metrics)if(find_metric(a,required)==nullptr)return {SelectionStatus::RejectedMetric,0.0,"policy-required metric missing"};
 double weighted=0.0,total_weight=0.0;
 for(std::size_t i=0;i<kMetricCount;++i){const auto metric=static_cast<Metric>(i);const auto* m=find_metric(a,metric);
  if(m==nullptr)continue;
  if(m->required&&m->weight<=0.0)return {SelectionStatus::RejectedMetric,0.0,"required metric must have positive weight"};
  if(m->weight>0.0){weighted+=m->utility*m->weight;total_weight+=m->weight;}
 }
 const auto* stability=find_metric(a,Metric::Stability);
 if(stability==nullptr||stability->utility<p.minimum_stability)return {SelectionStatus::RejectedStability,0.0,"stability evidence missing or below policy floor"};
 if(total_weight<=0.0)return {SelectionStatus::RejectedMetric,0.0,"no positively weighted metrics"};
 const double score=weighted/total_weight;
 if(!std::isfinite(score)||score<p.minimum_score)return {SelectionStatus::BelowMinimumScore,score,"weighted score below policy floor"};
 return {SelectionStatus::Eligible,score,"eligible for this workload only; score is not universal superiority"};
}
bool dominates(const AlgorithmEvidence& a,const AlgorithmEvidence& b) noexcept {
 if(a.algorithm_id.empty()||b.algorithm_id.empty()||a.workload_id.empty()||a.workload_id!=b.workload_id||!a.evidence_verified||!b.evidence_verified||a.evidence_digest.empty()||b.evidence_digest.empty()||!a.regression_passed||!b.regression_passed||!valid_metrics(a)||!valid_metrics(b))return false;
 bool strictly_better=false;
 for(std::size_t i=0;i<kMetricCount;++i){const auto metric=static_cast<Metric>(i);const auto* av=find_metric(a,metric);const auto* bv=find_metric(b,metric);
  if((av==nullptr)!=(bv==nullptr))return false;
  if(av==nullptr)continue;
  if(av->utility+kEpsilon<bv->utility)return false;
  if(av->utility>bv->utility+kEpsilon)strictly_better=true;
 }
 return strictly_better;
}
std::vector<RankedCandidate> rank(const std::vector<AlgorithmEvidence>& candidates,const SelectionPolicy& p) {
 std::vector<RankedCandidate> result;result.reserve(candidates.size());
 for(const auto& a:candidates){const auto e=evaluate(a,p);if(e.eligible())result.push_back({a.algorithm_id,e.score,false});}
 for(std::size_t i=0;i<result.size();++i){
  const auto ai=std::find_if(candidates.begin(),candidates.end(),[&](const auto& a){return a.algorithm_id==result[i].algorithm_id;});
  if(ai==candidates.end())continue;
  bool is_dominated=false;
  for(const auto& other:candidates){if(other.algorithm_id!=ai->algorithm_id&&dominates(other,*ai)){is_dominated=true;break;}}
  result[i].pareto_optimal=!is_dominated;
 }
 std::sort(result.begin(),result.end(),[](const auto& a,const auto& b){if(std::abs(a.score-b.score)>kEpsilon)return a.score>b.score;return a.algorithm_id<b.algorithm_id;});
 return result;
}
} // namespace mtbx::hi::patch10
