#include "mtbx/hi/development_coordinator_service.hpp"
#include <cstdio>
#include <fstream>
#include <iostream>
using namespace mtbx::hi;
static experiment::Record make_record(){
 using namespace experiment;Record r{};r.plan.experiment_id="exp-service-1";
 r.plan.baseline_id="baseline";r.plan.candidate_id="candidate";r.plan.workload_id="scene";
 r.plan.metric_id="frame";r.plan.metric_unit="ms";r.plan.baseline_source_ref="git:base";
 r.plan.candidate_source_ref="git:candidate";r.plan.expected_correctness_test_ref="test:correctness";
 r.plan.user_approved=true;r.state=State::Completed;r.sandbox.isolated_workspace=true;
 r.sandbox.resource_limits_enforced=true;r.sandbox.protected_paths_excluded=true;
 r.sandbox.network_disabled=true;r.sandbox.executor_id="executor";r.sandbox.run_id="sandbox-run";
 BenchmarkEvidence a{};a.algorithm_id="baseline";a.workload_id="scene";a.metric_id="frame";
 a.metric_unit="ms";a.hardware_id="hx470";a.compiler_id="msvc";a.build_id="build-1";
 a.evidence_ref="bench:base";a.value=10.0;a.samples=3;a.correctness_passed=true;
 a.licence_approved=true;a.isolated_run=true;auto b=a;b.algorithm_id="candidate";
 b.evidence_ref="bench:candidate";b.value=8.0;r.evidence={a,b};
 r.evaluation.decision=Decision::CandidatePromising;r.evaluation.baseline_mean=10.0;
 r.evaluation.candidate_mean=8.0;r.evaluation.relative_change=-0.2;
 r.evaluation.baseline_samples=3;r.evaluation.candidate_samples=3;return r;
}
static bridge::Metadata make_metadata(){bridge::Metadata m{};m.research_ref="research:1";
 m.licence_review_ref="licence:review";m.learning_ref="learning:1";
 m.failure_lesson_ref="lesson:old";m.licence_review_approved=true;return m;}
int main(){
 const std::string path="mtb_hi_coordinator_service_test.bin";std::remove(path.c_str());
 auto record=make_record();auto metadata=make_metadata();coordinator::Run output{};
 if(service::import_review_and_persist(record,metadata,path,output).status!=service::ServiceStatus::Ok)return 1;
 if(output.stage!=coordinator::Stage::AwaitingIntegrationApproval||output.integration_approved)return 2;
 coordinator::Run loaded{};if(coordinator::load_run(path,loaded).status!=coordinator::StoreStatus::Ok)return 3;
 if(loaded.run_id!="exp-service-1"||loaded.stage!=coordinator::Stage::AwaitingIntegrationApproval)return 4;
 if(service::import_review_and_persist(record,metadata,path,output).status!=service::ServiceStatus::DestinationExists)return 5;
 auto rejected=record;rejected.evaluation.decision=experiment::Decision::KeepBaseline;
 const std::string rejected_path="mtb_hi_coordinator_service_rejected.bin";std::remove(rejected_path.c_str());
 if(service::import_review_and_persist(rejected,metadata,rejected_path,output).status!=service::ServiceStatus::BridgeRejected)return 6;
 if(std::ifstream(rejected_path).good())return 7;
 auto badmeta=metadata;badmeta.licence_review_approved=false;
 const std::string bad_path="mtb_hi_coordinator_service_bad.bin";std::remove(bad_path.c_str());
 if(service::import_review_and_persist(record,badmeta,bad_path,output).status!=service::ServiceStatus::BridgeRejected)return 8;
 if(std::ifstream(bad_path).good())return 9;
 if(service::import_review_and_persist(record,metadata,"",output).status!=service::ServiceStatus::InvalidPath)return 10;
 std::remove(path.c_str());std::remove(rejected_path.c_str());std::remove(bad_path.c_str());
 std::cout<<"development_coordinator_service_tests: 10 checks passed\n";return 0;
}
