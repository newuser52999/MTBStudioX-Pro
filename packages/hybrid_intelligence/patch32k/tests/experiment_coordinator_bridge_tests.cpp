#include "mtbx/hi/experiment_coordinator_bridge.hpp"
#include <iostream>
using namespace mtbx::hi;
static experiment::Record make_record(){
 using namespace experiment;Record r{};
 r.plan.experiment_id="exp-1";r.plan.baseline_id="baseline";r.plan.candidate_id="candidate";
 r.plan.workload_id="scene";r.plan.metric_id="frame";r.plan.metric_unit="ms";
 r.plan.baseline_source_ref="git:base";r.plan.candidate_source_ref="git:candidate";
 r.plan.expected_correctness_test_ref="test:correctness";r.plan.user_approved=true;
 r.state=State::Completed;r.sandbox.isolated_workspace=true;r.sandbox.resource_limits_enforced=true;
 r.sandbox.protected_paths_excluded=true;r.sandbox.network_disabled=true;
 r.sandbox.executor_id="executor";r.sandbox.run_id="sandbox-run";
 BenchmarkEvidence a{};a.algorithm_id="baseline";a.workload_id="scene";a.metric_id="frame";a.metric_unit="ms";
 a.hardware_id="hx470";a.compiler_id="msvc";a.build_id="build-1";a.evidence_ref="bench:base";
 a.value=10.0;a.samples=3;a.correctness_passed=true;a.licence_approved=true;a.isolated_run=true;
 auto b=a;b.algorithm_id="candidate";b.evidence_ref="bench:candidate";b.value=8.0;
 r.evidence={a,b};r.evaluation.decision=Decision::CandidatePromising;
 r.evaluation.baseline_mean=10.0;r.evaluation.candidate_mean=8.0;r.evaluation.relative_change=-0.2;
 r.evaluation.baseline_samples=3;r.evaluation.candidate_samples=3;return r;
}
static Metadata meta(){Metadata m{};m.research_ref="research:1";m.licence_review_ref="licence:MIT-review";
 m.learning_ref="learning:1";m.failure_lesson_ref="lesson:old";m.licence_review_approved=true;return m;}
int main(){
 auto r=make_record();auto m=meta();coordinator::Run out{};
 if(import_completed_experiment(r,m,out).status!=BridgeStatus::Ok)return 1;
 if(out.stage!=coordinator::Stage::LearningRecorded||out.integration_approved)return 2;
 if(coordinator::request_integration(out).status!=coordinator::Status::Ok)return 3;
 if(coordinator::approve_integration(out,true).status!=coordinator::Status::PolicyViolation)return 4;
 auto no_lic=m;no_lic.licence_review_approved=false;
 if(import_completed_experiment(r,no_lic,out).status!=BridgeStatus::LicenceNotApproved)return 5;
 auto network=m;network.research_used_network=true;
 if(import_completed_experiment(r,network,out).status!=BridgeStatus::MissingMetadata)return 6;
 auto unsandboxed=r;unsandboxed.sandbox.protected_paths_excluded=false;
 if(import_completed_experiment(unsandboxed,m,out).status!=BridgeStatus::SandboxNotVerified)return 7;
 auto tampered=r;tampered.evaluation.candidate_mean=9.0;
 if(import_completed_experiment(tampered,m,out).status!=BridgeStatus::EvidenceMismatch)return 8;
 auto worse=r;worse.evaluation.decision=experiment::Decision::KeepBaseline;
 if(import_completed_experiment(worse,m,out).status!=BridgeStatus::CandidateNotPromising)return 9;
 auto mismatch=r;mismatch.evidence[1].hardware_id="different";
 if(import_completed_experiment(mismatch,m,out).status!=BridgeStatus::EvidenceMismatch)return 10;
 auto incomplete=r;incomplete.evidence.pop_back();
 if(import_completed_experiment(incomplete,m,out).status!=BridgeStatus::EvidenceMismatch)return 11;
 auto unapproved=r;unapproved.plan.user_approved=false;
 if(import_completed_experiment(unapproved,m,out).status!=BridgeStatus::InvalidExperiment)return 12;
 auto retained=out;auto bad=r;bad.evidence[1].correctness_passed=false;
 if(import_completed_experiment(bad,m,out).status!=BridgeStatus::EvidenceMismatch||
    out.run_id!=retained.run_id)return 13;
 std::cout<<"experiment_coordinator_bridge_tests: 13 checks passed\n";return 0;
}
