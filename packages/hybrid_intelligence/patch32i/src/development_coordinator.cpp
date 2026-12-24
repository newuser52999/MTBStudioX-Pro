#include "mtbx/hi/development_coordinator.hpp"
namespace mtbx::hi::coordinator {
namespace {
bool bounded(const std::string& s,std::size_t n=4096u) noexcept { return !s.empty()&&s.size()<=n; }
Result ok(const char* m){return {Status::Ok,m};}
Result bad(Status s,const char* m){return {s,m};}
bool terminal(Stage s) noexcept {return s==Stage::ApprovedForIntegration||s==Stage::Rejected||s==Stage::Failed||s==Stage::Cancelled;}
}
Result validate(const Run& r) noexcept {
 if(!bounded(r.run_id,256u)||!bounded(r.baseline_id,256u)||!bounded(r.candidate_id,256u)||
    !bounded(r.workload_id,256u)||r.baseline_id==r.candidate_id)
  return bad(Status::InvalidInput,"run, baseline, candidate and workload identities must be distinct and bounded");
 if(r.research_used_network&&!r.policy.internet_enabled)
  return bad(Status::PolicyViolation,"network research was recorded without internet permission");
 if(r.integration_approved&&(!r.policy.production_write_enabled||r.stage!=Stage::ApprovedForIntegration))
  return bad(Status::PolicyViolation,"integration approval conflicts with production-write policy or stage");
 return ok("run valid");
}
Result mark_research_ready(Run& r,const std::string& ref,bool network) {
 if(r.stage!=Stage::Draft)return bad(Status::InvalidTransition,"research can only be attached to a draft");
 if(!bounded(ref)|| (network&&!r.policy.internet_enabled))return bad(network?Status::PolicyViolation:Status::InvalidInput,"research reference invalid or internet permission absent");
 r.evidence.research_ref=ref;r.research_used_network=network;r.stage=Stage::ResearchReady;
 return ok("research evidence attached");
}
Result mark_candidate_ready(Run& r,const std::string& commit,const std::string& licence,bool approved) {
 if(r.stage!=Stage::ResearchReady)return bad(Status::InvalidTransition,"candidate requires completed research stage");
 if(!bounded(commit)||!bounded(licence))return bad(Status::InvalidInput,"source commit and licence reference are required");
 if(!approved)return bad(Status::MissingEvidence,"licence must be reviewed and approved before candidate build");
 r.evidence.source_commit=commit;r.evidence.licence_ref=licence;r.evidence.licence_approved=true;
 r.stage=Stage::CandidateReady;return ok("candidate and licence evidence attached");
}
Result mark_build_passed(Run& r,const std::string& ref) {
 if(r.stage!=Stage::CandidateReady)return bad(Status::InvalidTransition,"build can only follow an approved candidate");
 if(!bounded(ref))return bad(Status::MissingEvidence,"build evidence reference required");
 r.evidence.build_ref=ref;r.stage=Stage::BuildPassed;return ok("build evidence attached");
}
Result mark_tests_passed(Run& r,const std::string& ref,bool passed) {
 if(r.stage!=Stage::BuildPassed)return bad(Status::InvalidTransition,"tests can only follow a successful build");
 if(!passed)return fail(r,"correctness or regression tests failed");
 if(!bounded(ref))return bad(Status::MissingEvidence,"correctness evidence reference required");
 r.evidence.correctness_ref=ref;r.evidence.correctness_passed=true;r.stage=Stage::TestsPassed;
 return ok("correctness evidence attached");
}
Result mark_benchmarked(Run& r,const std::string& ref,bool comparable) {
 if(r.stage!=Stage::TestsPassed)return bad(Status::InvalidTransition,"benchmark requires passing correctness tests");
 if(!bounded(ref)||!comparable)return bad(Status::MissingEvidence,"comparable benchmark evidence is required");
 r.evidence.benchmark_ref=ref;r.evidence.benchmark_comparable=true;r.stage=Stage::Benchmarked;
 return ok("comparable benchmark evidence attached");
}
Result record_learning(Run& r,const std::string& learning,const std::string& failure) {
 if(r.stage!=Stage::Benchmarked)return bad(Status::InvalidTransition,"learning record requires completed benchmark");
 if(!bounded(learning))return bad(Status::MissingEvidence,"learning record reference is required");
 r.evidence.learning_ref=learning;
 if(!failure.empty()&&!bounded(failure))return bad(Status::InvalidInput,"failure lesson reference exceeds bounds");
 r.evidence.failure_lesson_ref=failure;r.stage=Stage::LearningRecorded;
 return ok("learning and failure lesson references attached");
}
Result request_integration(Run& r) {
 if(r.stage!=Stage::LearningRecorded)return bad(Status::InvalidTransition,"integration review requires recorded learning");
 if(!r.evidence.licence_approved||!r.evidence.correctness_passed||!r.evidence.benchmark_comparable)
  return bad(Status::MissingEvidence,"licence, correctness and comparable benchmark evidence are mandatory");
 r.stage=Stage::AwaitingIntegrationApproval;
 return ok("ready for separate human production-integration review");
}
Result approve_integration(Run& r,bool approval) {
 if(r.stage!=Stage::AwaitingIntegrationApproval)return bad(Status::InvalidTransition,"run is not awaiting integration approval");
 if(!approval)return bad(Status::ApprovalRequired,"explicit user approval is required");
 if(!r.policy.production_write_enabled)return bad(Status::PolicyViolation,"production writes are disabled by policy");
 r.integration_approved=true;r.stage=Stage::ApprovedForIntegration;
 return ok("integration approved; this coordinator does not perform the merge or production write");
}
Result reject(Run& r,const std::string& reason) {
 if(terminal(r.stage)||!bounded(reason))return bad(Status::InvalidTransition,"cannot reject terminal run or empty reason");
 r.decision_reason=reason;r.stage=Stage::Rejected;return ok("candidate rejected; evidence retained for learning");
}
Result fail(Run& r,const std::string& reason) {
 if(terminal(r.stage)||!bounded(reason))return bad(Status::InvalidTransition,"cannot fail terminal run or empty reason");
 r.decision_reason=reason;r.stage=Stage::Failed;return ok("failed experiment recorded; preserve lesson reference");
}
Result cancel(Run& r) {
 if(terminal(r.stage))return bad(Status::InvalidTransition,"run is already terminal");
 r.stage=Stage::Cancelled;r.decision_reason="cancelled by operator";return ok("run cancelled without production changes");
}
const char* stage_name(Stage s) noexcept {
 switch(s){case Stage::Draft:return "Draft";case Stage::ResearchReady:return "ResearchReady";
 case Stage::CandidateReady:return "CandidateReady";case Stage::BuildPassed:return "BuildPassed";
 case Stage::TestsPassed:return "TestsPassed";case Stage::Benchmarked:return "Benchmarked";
 case Stage::LearningRecorded:return "LearningRecorded";case Stage::AwaitingIntegrationApproval:return "AwaitingIntegrationApproval";
 case Stage::ApprovedForIntegration:return "ApprovedForIntegration";case Stage::Rejected:return "Rejected";
 case Stage::Failed:return "Failed";case Stage::Cancelled:return "Cancelled";}return "Draft";
}
}
