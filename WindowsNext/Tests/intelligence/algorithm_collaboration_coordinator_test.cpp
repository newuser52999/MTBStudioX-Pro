#include "intelligence/algorithm_collaboration_coordinator.hpp"
#include <iostream>
#include <stdexcept>
#include <string>
using namespace mtb::intelligence::collaboration;
namespace {
int passed=0,failed=0;
void check(bool ok,const char* n){if(ok){++passed;std::cout<<"PASS: "<<n<<'\n';}else{++failed;std::cerr<<"FAIL: "<<n<<'\n';}}
constexpr std::uint32_t mask=task_bit(TaskKind::CodeReview)|task_bit(TaskKind::AlgorithmDesign)|task_bit(TaskKind::Mathematics);
ModelAdapter model(std::string id,ModelFamily f,Locality l,Verdict v){ModelAdapter a;a.descriptor={std::move(id),f,l,mask,512,true,true,false};a.invoke=[v](const ReviewPrompt& p,const CancelCheck&){if(!p.independent_review)throw std::runtime_error("not independent");return ModelReview{v,"review summary","edge-case risk","add boundary test","test-model"};};return a;}
ReviewRequest request(){ReviewRequest r;r.algorithm_id="mtbx:bvh-refit";r.workload="dynamic scene";r.problem_statement="Review bounded BVH refit strategy";r.proposed_formula="O(n) bounded refit";r.proposed_source="// candidate source, inert";r.constraints="deterministic; bounded memory";r.task=TaskKind::CodeReview;r.memory_budget_mb=4096;r.request_external_review=true;return r;}
Policy local_policy(){Policy p;p.mode=OperatingMode::LocalAi;p.local_models_enabled=true;return p;}
NativeEvidence evidence(){return {"abc123","artifact:run-42",3,2,true,true,true,true};}
}
int main(){AlgorithmCollaborationCoordinator c;auto req=request();auto ev=evidence();
 auto qwen=model("qwen-coder",ModelFamily::Qwen,Locality::LoopbackService,Verdict::ApproveWithCaveats);
 auto deepseek=model("deepseek-reasoner",ModelFamily::DeepSeek,Locality::LoopbackService,Verdict::ApproveWithCaveats);
 auto gemma=model("gemma4-e4b",ModelFamily::Gemma,Locality::LoopbackService,Verdict::ApproveWithCaveats);
 auto remote=model("remote-review",ModelFamily::Other,Locality::RemoteService,Verdict::ApproveWithCaveats);
 {Policy p;p.mode=OperatingMode::LocalNative;int calls=0;auto q=qwen;q.invoke=[&](const ReviewPrompt&,const CancelCheck&){++calls;return ModelReview{};};auto r=c.review(req,p,{q,deepseek},ev);check(r.readiness==Readiness::NativeOnly&&calls==0,"Local Native performs zero model calls");}
 {auto p=local_policy();auto r=c.review(req,p,{qwen,deepseek,gemma},ev);check(r.ready_for_human_review()&&r.independent_approvals==3,"Qwen, DeepSeek and Gemma independently review with native evidence");check(r.human_approval_required&&!r.source_was_executed&&!r.production_changed,"Coordinator never executes or promotes candidate");check(r.reviewers[0].model_version=="test-model","Reviewer model version is retained");}
 {auto p=local_policy();p.local_models_enabled=false;p.mode=OperatingMode::Hybrid;p.internet_enabled=true;p.external_inference_consent=true;auto r=c.review(req,p,{remote},ev);check(r.reviewers.size()==1,"Hybrid remote review requires explicit internet and inference consent");}
 {auto p=local_policy();auto r=c.review(req,p,{qwen,deepseek,gemma},NativeEvidence{});check(r.readiness==Readiness::InsufficientEvidence,"Model consensus cannot replace native verification evidence");}
 {auto p=local_policy();auto reject=model("deepseek-reject",ModelFamily::DeepSeek,Locality::LoopbackService,Verdict::Reject);auto r=c.review(req,p,{qwen,reject,gemma},ev);check(r.readiness==Readiness::RejectedByReview,"Any independent rejection blocks review readiness");}
 {auto p=local_policy();auto duplicate=qwen;duplicate.descriptor.id="qwen-alias";auto r=c.review(req,p,{qwen,duplicate,deepseek},ev);check(r.reviewers.size()==2,"Duplicate model family cannot inflate independent consensus");}
 {auto p=local_policy();int calls=0;auto x=qwen;x.invoke=[&](const ReviewPrompt&,const CancelCheck& cancel){++calls;if(cancel&&cancel())return ModelReview{};return ModelReview{Verdict::ApproveWithCaveats,"ok","","","v"};};auto r=c.review(req,p,{x,deepseek},ev,[&]{return calls>=1;});check(r.error==Error::Cancelled&&r.reviewers.size()==1,"Cancellation stops subsequent model dispatch");}
 {auto p=local_policy();auto x=qwen;x.invoke=[](const ReviewPrompt&,const CancelCheck&)->ModelReview{throw std::runtime_error("adapter down");};auto r=c.review(req,p,{x,deepseek},ev);check(r.reviewers.size()==2&&r.reviewers[0].verdict==Verdict::Abstain,"Adapter exception is contained as abstention");}
 {auto p=local_policy();auto x=qwen;x.invoke=[](const ReviewPrompt&,const CancelCheck&){return ModelReview{Verdict::ApproveWithCaveats,std::string(20000,'x'),"","","v"};};auto r=c.review(req,p,{x,deepseek},ev);check(r.reviewers[0].verdict==Verdict::Abstain&&!r.ready_for_human_review(),"Oversized model output is bounded and abstains");}
 {auto p=local_policy();p.mode=OperatingMode::Hybrid;p.internet_enabled=true;p.external_inference_consent=true;auto x=req;x.contains_private_project_data=true;auto r=c.review(x,p,{remote},ev);check(r.error==Error::NoEligibleModels,"Private project data blocked without consent");p.private_data_consent=true;r=c.review(x,p,{remote},ev);check(r.reviewers.size()==1,"Explicit private-data consent permits remote review");auto paid=remote;paid.descriptor.id="paid-remote";paid.descriptor.paid_service=true;r=c.review(req,p,{paid},ev);check(r.error==Error::NoEligibleModels,"Paid provider blocked without separate paid consent");p.paid_provider_consent=true;r=c.review(req,p,{paid},ev);check(r.reviewers.size()==1,"Paid provider accepted only after separate paid consent");}
 {auto p=local_policy();auto x=req;x.max_reviewers=99;auto r=c.review(x,p,{qwen,deepseek},ev);check(r.error==Error::InvalidRequest,"Invalid limits rejected");x=req;x.task=static_cast<TaskKind>(255);r=c.review(x,p,{qwen,deepseek},ev);check(r.error==Error::InvalidRequest,"Invalid task enum rejected before bit shifting");p.mode=static_cast<OperatingMode>(255);r=c.review(req,p,{qwen,deepseek},ev);check(r.error==Error::InvalidRequest,"Invalid operating mode fails closed");}
 std::cout<<"SUMMARY passed="<<passed<<" failed="<<failed<<'\n';return failed?1:0;}
