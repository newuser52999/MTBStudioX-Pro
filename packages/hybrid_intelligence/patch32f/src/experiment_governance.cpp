#include "mtbx/hi/experiment_governance.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
namespace mtbx::hi::experiment {
namespace {
bool nonempty(const std::string& s,std::size_t max) noexcept { return !s.empty()&&s.size()<=max; }
Result result(Status s,const char* m) { return Result{s,m}; }
bool valid_attestation(const SandboxAttestation& a,const ResourceBudget& b) noexcept {
 return a.isolated_workspace&&a.resource_limits_enforced&&a.protected_paths_excluded&&
  (!b.network_allowed?a.network_disabled:true)&&nonempty(a.executor_id,256u)&&nonempty(a.run_id,256u);
}
bool compatible(const BenchmarkEvidence& a,const BenchmarkEvidence& b) noexcept {
 return a.workload_id==b.workload_id&&a.metric_id==b.metric_id&&a.metric_unit==b.metric_unit&&
  a.hardware_id==b.hardware_id&&a.compiler_id==b.compiler_id&&a.build_id==b.build_id&&
  a.lower_is_better==b.lower_is_better;
}
bool valid_evidence(const BenchmarkEvidence& e) noexcept {
 return nonempty(e.algorithm_id,256u)&&nonempty(e.workload_id,256u)&&
  nonempty(e.metric_id,256u)&&nonempty(e.metric_unit,64u)&&
  nonempty(e.hardware_id,256u)&&nonempty(e.compiler_id,256u)&&
  nonempty(e.build_id,256u)&&nonempty(e.evidence_ref,4096u)&&
  std::isfinite(e.value)&&e.value>=0.0&&e.samples>0u;
}
}
Result validate_plan(const ExperimentPlan& p) noexcept {
 if(!nonempty(p.experiment_id,256u)||!nonempty(p.baseline_id,256u)||
    !nonempty(p.candidate_id,256u)||p.baseline_id==p.candidate_id||
    !nonempty(p.workload_id,256u)||!nonempty(p.metric_id,256u)||
    !nonempty(p.metric_unit,64u)||!nonempty(p.baseline_source_ref,4096u)||
    !nonempty(p.candidate_source_ref,4096u)||
    !nonempty(p.expected_correctness_test_ref,4096u))
  return result(Status::InvalidPlan,"plan is missing required identities or provenance references");
 if(p.budget.max_wall_time_ms==0u||p.budget.max_memory_bytes==0u||
    p.budget.max_cpu_threads==0u||p.budget.max_repetitions<3u||p.budget.max_repetitions>10000u)
  return result(Status::ResourceLimitInvalid,"resource limits must be positive; repetitions must be 3..10000");
 return result(Status::Ok,"plan valid");
}
Result approve(Record& r,bool explicit_user_approval) {
 if(r.state!=State::Draft) return result(Status::InvalidTransition,"only a draft plan can be approved");
 const auto v=validate_plan(r.plan); if(v.status!=Status::Ok) return v;
 if(!explicit_user_approval) return result(Status::ApprovalRequired,"explicit user approval is required");
 r.plan.user_approved=true;r.state=State::Approved;
 return result(Status::Ok,"experiment approved; no code has been executed");
}
Result start(Record& r,const SandboxAttestation& a) {
 if(r.state!=State::Approved) return result(Status::InvalidTransition,"only an approved experiment can start");
 if(!r.plan.user_approved) return result(Status::ApprovalRequired,"user approval missing");
 if(!valid_attestation(a,r.plan.budget))
  return result(Status::SandboxNotVerified,"isolated workspace, resource enforcement, protected-path exclusion and network policy must be attested");
 r.sandbox=a;r.state=State::Running;
 return result(Status::Ok,"experiment marked running after sandbox attestation");
}
Result add_evidence(Record& r,const BenchmarkEvidence& e) {
 if(r.state!=State::Running) return result(Status::InvalidTransition,"evidence can only be added while running");
 if(!valid_evidence(e)||!e.isolated_run||!r.sandbox.isolated_workspace)
  return result(Status::EvidenceRejected,"evidence is malformed or not from an attested isolated run");
 if(e.algorithm_id!=r.plan.baseline_id&&e.algorithm_id!=r.plan.candidate_id)
  return result(Status::EvidenceRejected,"evidence algorithm does not match the plan");
 if(e.workload_id!=r.plan.workload_id||e.metric_id!=r.plan.metric_id||e.metric_unit!=r.plan.metric_unit)
  return result(Status::EvidenceRejected,"evidence workload or metric does not match the plan");
 if(!e.correctness_passed||!e.licence_approved)
  return result(Status::EvidenceRejected,"correctness and licence approval are mandatory");
 std::uint64_t total=0u;
 for(const auto& old:r.evidence) {
  if(old.algorithm_id==e.algorithm_id) {
   if(!compatible(old,e)) return result(Status::EvidenceRejected,"hardware/compiler/build provenance differs between repetitions");
   if(old.samples>std::numeric_limits<std::uint64_t>::max()-total)
    return result(Status::EvidenceRejected,"sample count overflow");
   total+=old.samples;
  }
 }
 if(e.samples>r.plan.budget.max_repetitions-total)
  return result(Status::EvidenceRejected,"sample count exceeds plan repetition budget");
 r.evidence.push_back(e);
 return result(Status::Ok,"benchmark evidence recorded");
}
Result complete(Record& r,std::uint64_t wall,std::uint64_t memory,std::uint32_t threads) {
 if(r.state!=State::Running) return result(Status::InvalidTransition,"only a running experiment can complete");
 if(wall>r.plan.budget.max_wall_time_ms||memory>r.plan.budget.max_memory_bytes||
    threads>r.plan.budget.max_cpu_threads) {
  r.state=State::Failed;r.failure_reason="actual resource use exceeded the approved budget";
  return result(Status::ResourceLimitInvalid,r.failure_reason.c_str());
 }
 std::uint64_t base_n=0u,candidate_n=0u;
 long double base_sum=0.0L,candidate_sum=0.0L;
 const BenchmarkEvidence* base_ref=nullptr;
 const BenchmarkEvidence* candidate_ref=nullptr;
 for(const auto& e:r.evidence) {
  auto*& ref=e.algorithm_id==r.plan.baseline_id?base_ref:candidate_ref;
  if(ref&&!compatible(*ref,e)) return result(Status::EvidenceRejected,"inconsistent evidence provenance");
  ref=&e;
  auto& n=e.algorithm_id==r.plan.baseline_id?base_n:candidate_n;
  auto& sum=e.algorithm_id==r.plan.baseline_id?base_sum:candidate_sum;
  if(e.samples>std::numeric_limits<std::uint64_t>::max()-n)
   return result(Status::EvidenceRejected,"sample count overflow");
  n+=e.samples;sum+=static_cast<long double>(e.value)*static_cast<long double>(e.samples);
 }
 if(!base_ref||!candidate_ref||base_n<3u||candidate_n<3u) {
  r.state=State::Failed;r.failure_reason="at least three valid samples for both algorithms are required";
  return result(Status::EvidenceIncomplete,r.failure_reason.c_str());
 }
 if(!compatible(*base_ref,*candidate_ref)) {
  return result(Status::EvidenceRejected,"baseline and candidate must use identical workload, metric, units, hardware, compiler, build and metric direction");
 }
 auto& ev=r.evaluation;
 ev.baseline_samples=base_n;ev.candidate_samples=candidate_n;
 ev.baseline_mean=static_cast<double>(base_sum/static_cast<long double>(base_n));
 ev.candidate_mean=static_cast<double>(candidate_sum/static_cast<long double>(candidate_n));
 if(ev.baseline_mean==0.0) {
  ev.decision=ev.candidate_mean==0.0?Decision::KeepBaseline:Decision::Inconclusive;
  ev.relative_change=0.0;
 } else {
  ev.relative_change=(ev.candidate_mean-ev.baseline_mean)/ev.baseline_mean;
  const bool candidate_better=base_ref->lower_is_better?
    ev.candidate_mean<ev.baseline_mean:ev.candidate_mean>ev.baseline_mean;
  ev.decision=candidate_better?Decision::CandidatePromising:Decision::KeepBaseline;
 }
 ev.explanation="workload-specific weighted mean only; recommendation requires human review; no automatic promotion";
 r.state=State::Completed;
 return result(Status::Ok,"experiment completed; review the workload-specific recommendation");
}
Result fail(Record& r,const std::string& reason) {
 if(r.state!=State::Running||reason.empty()||reason.size()>4096u)
  return result(Status::InvalidTransition,"failure requires a running experiment and a bounded reason");
 r.state=State::Failed;r.failure_reason=reason;return result(Status::Ok,"failure lesson recorded in experiment record");
}
Result cancel(Record& r) {
 if(r.state!=State::Approved&&r.state!=State::Running)
  return result(Status::InvalidTransition,"only an approved or running experiment can be cancelled");
 r.state=State::Cancelled;return result(Status::Ok,"experiment cancelled; no production changes made");
}
const char* state_name(State s) noexcept {
 switch(s){case State::Draft:return "Draft";case State::Approved:return "Approved";case State::Running:return "Running";case State::Completed:return "Completed";case State::Failed:return "Failed";case State::Cancelled:return "Cancelled";}return "Draft";
}
const char* status_name(Status s) noexcept {
 switch(s){case Status::Ok:return "Ok";case Status::InvalidPlan:return "InvalidPlan";case Status::ApprovalRequired:return "ApprovalRequired";case Status::InvalidTransition:return "InvalidTransition";case Status::SandboxNotVerified:return "SandboxNotVerified";case Status::EvidenceRejected:return "EvidenceRejected";case Status::EvidenceIncomplete:return "EvidenceIncomplete";case Status::ResourceLimitInvalid:return "ResourceLimitInvalid";}return "InvalidPlan";
}
const char* decision_name(Decision d) noexcept {
 switch(d){case Decision::Inconclusive:return "Inconclusive";case Decision::KeepBaseline:return "KeepBaseline";case Decision::CandidatePromising:return "CandidatePromising";case Decision::RejectCandidate:return "RejectCandidate";}return "Inconclusive";
}
}
