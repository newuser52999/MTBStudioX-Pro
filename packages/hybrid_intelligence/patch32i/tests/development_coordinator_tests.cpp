#include "mtbx/hi/development_coordinator.hpp"
#include <iostream>
using namespace mtbx::hi::coordinator;
static Run make_run() {
 Run r{};r.run_id="run-1";r.baseline_id="old";r.candidate_id="new";r.workload_id="physics-scene";
 return r;
}
int main() {
 auto r=make_run();
 if(validate(r).status!=Status::Ok)return 1;
 if(mark_candidate_ready(r,"commit","MIT",true).status!=Status::InvalidTransition)return 2;
 if(mark_research_ready(r,"research:web",true).status!=Status::PolicyViolation)return 3;
 if(mark_research_ready(r,"research:local",false).status!=Status::Ok)return 4;
 if(mark_candidate_ready(r,"commit:abc","licence:MIT",false).status!=Status::MissingEvidence)return 5;
 if(mark_candidate_ready(r,"commit:abc","licence:MIT",true).status!=Status::Ok)return 6;
 if(mark_build_passed(r,"build:1").status!=Status::Ok)return 7;
 if(mark_tests_passed(r,"test:1",true).status!=Status::Ok)return 8;
 if(mark_benchmarked(r,"bench:1",false).status!=Status::MissingEvidence)return 9;
 if(mark_benchmarked(r,"bench:1",true).status!=Status::Ok)return 10;
 if(record_learning(r,"learning:1","failure:old-algorithm").status!=Status::Ok)return 11;
 if(request_integration(r).status!=Status::Ok)return 12;
 if(approve_integration(r,true).status!=Status::PolicyViolation)return 13;
 r.policy.production_write_enabled=true;
 if(approve_integration(r,false).status!=Status::ApprovalRequired)return 14;
 if(approve_integration(r,true).status!=Status::Ok||r.stage!=Stage::ApprovedForIntegration)return 15;
 if(approve_integration(r,true).status!=Status::InvalidTransition)return 16;
 auto f=make_run();mark_research_ready(f,"research:1",false);mark_candidate_ready(f,"commit:1","licence:1",true);
 if(mark_build_passed(f,"").status!=Status::MissingEvidence)return 17;
 if(mark_build_passed(f,"build:1").status!=Status::Ok)return 18;
 if(mark_tests_passed(f,"",false).status!=Status::Ok||f.stage!=Stage::Failed)return 19;
 auto x=make_run();if(cancel(x).status!=Status::Ok||cancel(x).status!=Status::InvalidTransition)return 20;
 auto y=make_run();if(reject(y,"benchmark regression").status!=Status::Ok||y.stage!=Stage::Rejected)return 21;
 auto z=make_run();if(fail(z,"compiler error").status!=Status::Ok||z.stage!=Stage::Failed)return 22;
 auto invalid=make_run();invalid.candidate_id=invalid.baseline_id;
 if(validate(invalid).status!=Status::InvalidInput)return 23;
 auto remote=make_run();remote.policy.internet_enabled=true;
 if(mark_research_ready(remote,"research:remote",true).status!=Status::Ok)return 24;
 std::cout<<"development_coordinator_tests: 24 checks passed\n";return 0;
}
