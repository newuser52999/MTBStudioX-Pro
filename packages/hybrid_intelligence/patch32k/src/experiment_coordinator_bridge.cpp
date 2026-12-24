#include "mtbx/hi/experiment_coordinator_bridge.hpp"
#include <algorithm>
#include <cmath>
#include <utility>
#include <limits>
namespace mtbx::hi::bridge {
namespace {
BridgeResult result(BridgeStatus s,const char* m){return {s,m};}
bool text(const std::string& s,std::size_t max=4096u){return !s.empty()&&s.size()<=max;}
bool compatible(const experiment::BenchmarkEvidence& a,const experiment::BenchmarkEvidence& b){
 return a.workload_id==b.workload_id&&a.metric_id==b.metric_id&&a.metric_unit==b.metric_unit&&
  a.hardware_id==b.hardware_id&&a.compiler_id==b.compiler_id&&a.build_id==b.build_id&&
  a.lower_is_better==b.lower_is_better;
}
bool close(double a,double b){
 if(!std::isfinite(a)||!std::isfinite(b))return false;
 const double scale=std::max(1.0,std::max(std::abs(a),std::abs(b)));
 return std::abs(a-b)<=1.0e-9*scale;
}
}
BridgeResult import_completed_experiment(const experiment::Record& record,const Metadata& meta,coordinator::Run& destination){
 using namespace experiment;
 if(record.state!=State::Completed||!record.plan.user_approved||
    validate_plan(record.plan).status!=Status::Ok)
  return result(BridgeStatus::InvalidExperiment,"only a user-approved, completed, valid experiment can be imported");
 const auto& a=record.sandbox;
 if(!a.isolated_workspace||!a.resource_limits_enforced||!a.protected_paths_excluded||
    (!record.plan.budget.network_allowed&&!a.network_disabled)||
    !text(a.executor_id,256u)||!text(a.run_id,256u))
  return result(BridgeStatus::SandboxNotVerified,"experiment lacks required sandbox attestation");
 if(!text(meta.research_ref)||!text(meta.licence_review_ref)||!text(meta.learning_ref))
  return result(BridgeStatus::MissingMetadata,"research, licence-review and learning references are mandatory");
 if(meta.research_used_network&&!record.plan.budget.network_allowed)
  return result(BridgeStatus::MissingMetadata,"network research conflicts with experiment network policy");
 if(!meta.licence_review_approved)
  return result(BridgeStatus::LicenceNotApproved,"independent licence review must be approved");
 const BenchmarkEvidence* baseline=nullptr;
 const BenchmarkEvidence* candidate=nullptr;
 std::uint64_t baseline_n=0u,candidate_n=0u;
 long double baseline_sum=0.0L,candidate_sum=0.0L;
 for(const auto& e:record.evidence){
  if(!text(e.algorithm_id,256u)||!text(e.evidence_ref)||!e.correctness_passed||
     !e.licence_approved||!e.isolated_run||!std::isfinite(e.value)||e.value<0.0||e.samples==0u)
   return result(BridgeStatus::EvidenceMismatch,"benchmark evidence is incomplete or failed validation");
  if(e.workload_id!=record.plan.workload_id||e.metric_id!=record.plan.metric_id||
     e.metric_unit!=record.plan.metric_unit)
   return result(BridgeStatus::EvidenceMismatch,"evidence does not match approved workload and metric");
  const BenchmarkEvidence** selected=nullptr;
  std::uint64_t* count=nullptr;long double* sum=nullptr;
  if(e.algorithm_id==record.plan.baseline_id){selected=&baseline;count=&baseline_n;sum=&baseline_sum;}
  else if(e.algorithm_id==record.plan.candidate_id){selected=&candidate;count=&candidate_n;sum=&candidate_sum;}
  else return result(BridgeStatus::EvidenceMismatch,"unexpected algorithm identity in experiment evidence");
  if(*selected&&!compatible(**selected,e))
   return result(BridgeStatus::EvidenceMismatch,"repeated benchmark provenance is inconsistent");
  if(*count>std::numeric_limits<std::uint64_t>::max()-e.samples)
   return result(BridgeStatus::EvidenceMismatch,"sample count overflow");
  *count+=e.samples;*sum+=static_cast<long double>(e.value)*static_cast<long double>(e.samples);
  *selected=&e;
 }
 if(!baseline||!candidate||baseline_n<3u||candidate_n<3u||\n    baseline_n>record.plan.budget.max_repetitions||candidate_n>record.plan.budget.max_repetitions||
    !compatible(*baseline,*candidate)||baseline_n!=record.evaluation.baseline_samples||
    candidate_n!=record.evaluation.candidate_samples)
  return result(BridgeStatus::EvidenceMismatch,"baseline/candidate evidence counts or provenance do not match evaluation");
 const double bm=static_cast<double>(baseline_sum/static_cast<long double>(baseline_n));
 const double cm=static_cast<double>(candidate_sum/static_cast<long double>(candidate_n));
 const double relative=bm==0.0?0.0:(cm-bm)/bm;
 if(!close(bm,record.evaluation.baseline_mean)||!close(cm,record.evaluation.candidate_mean)||
    !close(relative,record.evaluation.relative_change))
  return result(BridgeStatus::EvidenceMismatch,"stored evaluation does not match recomputed benchmark means");
 const bool better=baseline->lower_is_better?cm<bm:cm>bm;
 if(record.evaluation.decision!=Decision::CandidatePromising||!better)
  return result(BridgeStatus::CandidateNotPromising,"only a candidate with a reproducible measured improvement can enter integration review");
 coordinator::Run run{};
 run.run_id=record.plan.experiment_id;run.baseline_id=record.plan.baseline_id;
 run.candidate_id=record.plan.candidate_id;run.workload_id=record.plan.workload_id;
 run.policy.internet_enabled=record.plan.budget.network_allowed;
 auto step=coordinator::mark_research_ready(run,meta.research_ref,meta.research_used_network);
 if(step.status!=coordinator::Status::Ok)return result(BridgeStatus::CoordinatorRejected,"coordinator rejected research evidence");
 step=coordinator::mark_candidate_ready(run,record.plan.candidate_source_ref,
  meta.licence_review_ref,meta.licence_review_approved);
 if(step.status!=coordinator::Status::Ok)return result(BridgeStatus::CoordinatorRejected,"coordinator rejected candidate or licence evidence");
 step=coordinator::mark_build_passed(run,candidate->build_id);
 if(step.status!=coordinator::Status::Ok)return result(BridgeStatus::CoordinatorRejected,"coordinator rejected build evidence");
 step=coordinator::mark_tests_passed(run,record.plan.expected_correctness_test_ref,true);
 if(step.status!=coordinator::Status::Ok)return result(BridgeStatus::CoordinatorRejected,"coordinator rejected correctness evidence");
 step=coordinator::mark_benchmarked(run,candidate->evidence_ref,true);
 if(step.status!=coordinator::Status::Ok)return result(BridgeStatus::CoordinatorRejected,"coordinator rejected benchmark evidence");
 step=coordinator::record_learning(run,meta.learning_ref,meta.failure_lesson_ref);
 if(step.status!=coordinator::Status::Ok)return result(BridgeStatus::CoordinatorRejected,"coordinator rejected learning evidence");
 destination=std::move(run);
 return result(BridgeStatus::Ok,"verified completed experiment imported; production integration still requires separate approval");
}
const char* bridge_status_name(BridgeStatus s) noexcept {
 switch(s){case BridgeStatus::Ok:return "Ok";case BridgeStatus::InvalidExperiment:return "InvalidExperiment";
 case BridgeStatus::MissingMetadata:return "MissingMetadata";case BridgeStatus::LicenceNotApproved:return "LicenceNotApproved";
 case BridgeStatus::SandboxNotVerified:return "SandboxNotVerified";case BridgeStatus::EvidenceMismatch:return "EvidenceMismatch";
 case BridgeStatus::CandidateNotPromising:return "CandidateNotPromising";case BridgeStatus::CoordinatorRejected:return "CoordinatorRejected";}
 return "InvalidExperiment";
}
}
