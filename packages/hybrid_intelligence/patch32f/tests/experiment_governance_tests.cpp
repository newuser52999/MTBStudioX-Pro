#include "mtbx/hi/experiment_governance.hpp"
#include <iostream>
using namespace mtbx::hi::experiment;
static ExperimentPlan plan() {
 ExperimentPlan p{};p.experiment_id="xp-1";p.baseline_id="solver-old";p.candidate_id="solver-new";
 p.workload_id="scene-small";p.metric_id="frame-time";p.metric_unit="ms";
 p.baseline_source_ref="git:baseline";p.candidate_source_ref="git:candidate";
 p.expected_correctness_test_ref="test:physics";return p;
}
static BenchmarkEvidence evidence(const char* id,double value,const char* ref) {
 BenchmarkEvidence e{};e.algorithm_id=id;e.workload_id="scene-small";e.metric_id="frame-time";
 e.metric_unit="ms";e.hardware_id="amd-hx470";e.compiler_id="msvc-19";
 e.build_id="build-abc";e.evidence_ref=ref;e.value=value;e.samples=3;
 e.correctness_passed=true;e.licence_approved=true;e.isolated_run=true;return e;
}
int main() {
 Record r{};r.plan=plan();
 if(validate_plan(r.plan).status!=Status::Ok) return 1;
 if(approve(r,false).status!=Status::ApprovalRequired||r.state!=State::Draft) return 2;
 if(approve(r,true).status!=Status::Ok||r.state!=State::Approved) return 3;
 SandboxAttestation bad{};bad.isolated_workspace=true;bad.resource_limits_enforced=true;
 bad.protected_paths_excluded=true;bad.executor_id="test";bad.run_id="run";
 if(start(r,bad).status!=Status::SandboxNotVerified) return 4;
 auto good=bad;good.network_disabled=true;
 if(start(r,good).status!=Status::Ok||r.state!=State::Running) return 5;
 auto a=evidence("solver-old",10.0,"bench:a");auto b=evidence("solver-new",8.0,"bench:b");
 if(add_evidence(r,a).status!=Status::Ok||add_evidence(r,b).status!=Status::Ok) return 6;
 if(add_evidence(r,evidence("unknown",2.0,"bench:x")).status!=Status::EvidenceRejected) return 7;
 auto wrong=b;wrong.hardware_id="other";if(add_evidence(r,wrong).status!=Status::EvidenceRejected) return 8;
 wrong=b;wrong.licence_approved=false;if(add_evidence(r,wrong).status!=Status::EvidenceRejected) return 9;
 if(complete(r,1000,1024,2).status!=Status::Ok||r.state!=State::Completed||
    r.evaluation.decision!=Decision::CandidatePromising) return 10;
 if(r.evaluation.explanation.find("no automatic promotion")==std::string::npos) return 11;
 Record limited{};limited.plan=plan();limited.plan.budget.max_wall_time_ms=10;
 approve(limited,true);start(limited,good);add_evidence(limited,a);add_evidence(limited,b);
 if(complete(limited,11,100,1).status!=Status::ResourceLimitInvalid||limited.state!=State::Failed) return 12;
 Record missing{};missing.plan=plan();approve(missing,true);start(missing,good);
 if(complete(missing,1,1,1).status!=Status::EvidenceIncomplete) return 13;
 Record cancelled{};cancelled.plan=plan();approve(cancelled,true);
 if(cancel(cancelled).status!=Status::Ok||cancelled.state!=State::Cancelled) return 14;
 Record mismatch{};mismatch.plan=plan();approve(mismatch,true);start(mismatch,good);
 auto ma=a;auto mb=b;mb.compiler_id="different-compiler";
 add_evidence(mismatch,ma);add_evidence(mismatch,mb);
 if(complete(mismatch,100,100,1).status!=Status::EvidenceRejected) return 17;
 Record invalid{};invalid.plan=plan();invalid.plan.budget.max_repetitions=2;
 if(validate_plan(invalid.plan).status!=Status::ResourceLimitInvalid) return 15;
 Record failed{};failed.plan=plan();approve(failed,true);start(failed,good);
 if(fail(failed,"candidate crashes on contact manifold").status!=Status::Ok||
    failed.state!=State::Failed||failed.failure_reason.empty()) return 16;
 std::cout<<"experiment_governance_tests: 17 checks passed\n";return 0;
}
