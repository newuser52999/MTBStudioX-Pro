#include "mtbx/hi/algorithm_discovery.hpp"
#include <cstdio>
using namespace mtbx::hi::patch11;
static Candidate valid(){Candidate c{};c.algorithm_id="new-renderer";c.version="2";c.workload_id="movie-4k";c.source_uri="archive://sha256/source";c.evidence_digest="sha256:evidence";c.license_id="MIT";c.lesson="Tiled scheduling reduced tail latency; retain edge-case fallback.";c.baseline_score=0.70;c.candidate_score=0.82;c.stability=0.99;c.estimated_memory_bytes=512;c.source_verified=true;c.evidence_verified=true;c.license_commercially_approved=true;c.regression_passed=true;c.sandbox_isolated=true;return c;}
int main(){Policy p{"movie-4k",0.05,0.95,1024};auto c=valid();auto e=evaluate_candidate(c,p);if(e.outcome!=Outcome::EligibleForApproval||e.next_stage!=Stage::AwaitingApproval||!e.may_request_human_approval)return 1;
auto x=c;x.workload_id="game";if(evaluate_candidate(x,p).outcome!=Outcome::RejectWorkload)return 2;
x=c;x.source_verified=false;if(evaluate_candidate(x,p).outcome!=Outcome::RejectProvenance)return 3;
x=c;x.license_commercially_approved=false;if(evaluate_candidate(x,p).outcome!=Outcome::RejectLicense)return 4;
x=c;x.regression_passed=false;if(evaluate_candidate(x,p).outcome!=Outcome::RejectRegression)return 5;
x=c;x.stability=0.5;if(evaluate_candidate(x,p).outcome!=Outcome::RejectStability)return 6;
x=c;x.estimated_memory_bytes=2048;if(evaluate_candidate(x,p).outcome!=Outcome::RejectMemory)return 7;
x=c;x.candidate_score=0.71;if(evaluate_candidate(x,p).outcome!=Outcome::RejectNoImprovement)return 8;
x=c;x.lesson.clear();if(evaluate_candidate(x,p).outcome!=Outcome::RejectIncompleteLesson)return 9;
x=c;x.candidate_score=2.0;if(evaluate_candidate(x,p).outcome!=Outcome::RejectInvalidScore)return 10;
x=c;x.sandbox_isolated=false;if(evaluate_candidate(x,p).outcome!=Outcome::RejectProvenance)return 11;
auto record=make_learning_record(c,e);if(record.lesson!=c.lesson||record.evidence_digest!=c.evidence_digest||record.outcome!=Outcome::EligibleForApproval)return 12;
std::puts("algorithm_discovery_tests: 12 checks passed");return 0;}
