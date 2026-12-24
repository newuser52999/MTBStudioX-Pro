#include "mtbx/hi/algorithm_evaluation.hpp"
#include <cstdio>
#include <limits>
using namespace mtbx::hi::patch06;
namespace {
int checks=0; int failures=0;
void check(bool ok,const char* expr,int line){++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL %d: %s\n",line,expr);}}
AlgorithmProfile active{"astar-v1","pathfinding","1","grid-v1",Lifecycle::Active};
AlgorithmProfile challenger{"astar-v2","pathfinding","2","grid-v1",Lifecycle::Challenger};
BenchmarkEvidence baseline{100u,100u,0.80,10.0,128.0,0.0001,1.0,1.0,true,true,true,true};
BenchmarkEvidence better{100u,100u,0.84,9.5,120.0,0.0001,1.0,1.0,true,true,true,true};
}
#define CHECK(x) check((x),#x,__LINE__)
int main(){
    EvaluationPolicy policy{};
    CHECK(valid_evidence(baseline));
    CHECK(compare(active,baseline,challenger,better,policy).decision==Decision::CandidateForReplacement);
    BenchmarkEvidence sparse=better; sparse.sample_count=2u;
    CHECK(compare(active,baseline,challenger,sparse,policy).decision==Decision::RunMoreTests);
    BenchmarkEvidence unsafe=better; unsafe.safety_passed=false;
    CHECK(compare(active,baseline,challenger,unsafe,policy).decision==Decision::RejectChallenger);
    BenchmarkEvidence slow=better; slow.latency_ms=20.0;
    CHECK(compare(active,baseline,challenger,slow,policy).decision==Decision::KeepFallback);
    BenchmarkEvidence weaker=better; weaker.quality_score=0.70;
    const Evaluation retirement=compare(active,baseline,challenger,weaker,policy);
    CHECK(retirement.decision==Decision::CandidateForRetirement);
    CHECK(!may_retire(retirement,RetirementApproval{true,true,true,false}));
    CHECK(may_retire(retirement,RetirementApproval{true,true,true,true}));
    AlgorithmProfile incompatible=challenger; incompatible.compatibility_key="different-output-contract";
    CHECK(compare(active,baseline,incompatible,better,policy).decision==Decision::InvalidEvidence);
    BenchmarkEvidence nan=better; nan.quality_score=std::numeric_limits<double>::quiet_NaN();
    CHECK(!valid_evidence(nan));
    BenchmarkEvidence low_coverage=better; low_coverage.workload_coverage=0.5;
    CHECK(compare(active,baseline,challenger,low_coverage,policy).decision==Decision::RunMoreTests);
    std::printf("algorithm_evaluation_tests: %d/%d passed (%d failed)\n",checks-failures,checks,failures);
    return failures==0?0:1;
}
