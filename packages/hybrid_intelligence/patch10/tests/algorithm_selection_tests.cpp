#include "mtbx/hi/algorithm_selection.hpp"
#include <cstdio>
using namespace mtbx::hi::patch10;
static AlgorithmEvidence make(const char* id,double quality,double latency,double memory,double stability){
 AlgorithmEvidence a{};a.algorithm_id=id;a.version="1";a.workload_id="film-4k";a.evidence_digest="sha256:test";a.evidence_verified=true;a.regression_passed=true;
 a.metrics={{Metric::Quality,quality,0.40,true},{Metric::Latency,latency,0.25,true},{Metric::Memory,memory,0.15,true},{Metric::Stability,stability,0.20,true}};return a;
}
int main(){
 SelectionPolicy p{"film-4k",0.5,0.8,{Metric::Quality,Metric::Latency,Metric::Memory,Metric::Stability}};
 auto a=make("alpha",0.9,0.8,0.7,0.95);if(!evaluate(a,p).eligible())return 1;
 auto wrong=a;wrong.workload_id="game-rt";if(evaluate(wrong,p).status!=SelectionStatus::RejectedWorkload)return 2;
 auto unverified=a;unverified.evidence_verified=false;if(evaluate(unverified,p).status!=SelectionStatus::RejectedEvidence)return 3;
 auto failing=a;failing.regression_passed=false;if(evaluate(failing,p).status!=SelectionStatus::RejectedRegression)return 4;
 auto unstable=a;unstable.metrics[3].utility=0.2;if(evaluate(unstable,p).status!=SelectionStatus::RejectedStability)return 5;
 auto bad=a;bad.metrics[0].utility=1.2;if(evaluate(bad,p).status!=SelectionStatus::RejectedMetric)return 6;
 auto missing=a;missing.metrics.pop_back();if(evaluate(missing,p).status!=SelectionStatus::RejectedMetric)return 7;
 auto b=make("beta",0.8,0.7,0.6,0.9);if(!dominates(a,b))return 8;
 auto c=make("tradeoff",0.95,0.5,0.4,0.82);if(dominates(a,c)||dominates(c,a))return 9;
 auto ranked=rank({b,a,c},p);if(ranked.size()!=3||ranked[0].algorithm_id!="alpha"||!ranked[0].pareto_optimal)return 10;
 auto tied=rank({make("zeta",0.9,0.8,0.7,0.95),make("eta",0.9,0.8,0.7,0.95)},p);if(tied.size()!=2||tied[0].algorithm_id!="eta")return 11;
 std::puts("algorithm_selection_tests: 11 checks passed");return 0;
}
