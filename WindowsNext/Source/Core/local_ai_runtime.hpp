#pragma once
#include "mtb_ai_intelligence.hpp"
#include "intelligence/local_learning_context.hpp"
#ifdef _WIN32
#include "npu_detection.hpp"
#endif
#include "sim_make_ai_policy.hpp"
#include "../../../integrations/HybridAI/provider_selector.hpp"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace mtb::ai {

struct AiTaskRequest {
 std::string prompt;
 std::string domain;
 std::size_t max_context_hits=3;
 bool allow_remote=false;
 bool learn_on_success=false;
 std::string learn_entry_id;
};

struct AiTaskResponse {
 bool ok=false;
 Provider provider=Provider::None;
 bool used_remote=false;
 bool used_offline_fallback=false;
 // Offline reasoning score. Generated text has no calibrated confidence.
 double confidence=0.0;
 std::string text;
 std::string provenance;
 std::vector<LocalKnowledgeMatch> context_hits;
 std::vector<std::string> warnings;
 std::vector<std::string> action_steps;
 std::vector<std::string> local_evidence_ids;
};

class AiInferenceProvider {
public:
 virtual ~AiInferenceProvider()=default;
 virtual Provider id()const=0;
 virtual bool ready()const=0;
 virtual bool supports_task(const std::string& domain)const=0;
 virtual bool execute(const AiTaskRequest& request,
                      const std::vector<LocalKnowledgeMatch>& local_context,
                      std::string& response_text,
                      std::string& provenance_out)=0;
 virtual bool accepts_local_evidence()const{return false;}
 virtual bool execute_local(const AiTaskRequest& request,
                            const std::vector<LocalKnowledgeMatch>& local_context,
                            const LocalInferenceEvidence&,
                            std::string& response_text,std::string& provenance_out) {
  return execute(request,local_context,response_text,provenance_out);
 }
};

// Local-first MTB AI orchestrator. Combines local hardware/model execution
// (NPU -> GPU -> CPU) with IntelligenceCore (Memory, Reasoning, Retrieval)
// so MTB AI continues reasoning intelligently across all five studios even
// without external AI services.
class LocalAiRuntime {
 std::vector<AiInferenceProvider*> providers_;
 IntelligenceCore intelligence_;
 LocalLearningContext learning_;
 ProviderHealthTracker health_{2,30};
 bool offline_first_=true;
 bool online_allowed_=false;
 bool paid_allowed_=false;
 bool external_data_allowed_=false;
 std::uint64_t tick_=0;

 static std::string synthesize_offline_answer(const ReasoningResult& reasoning) {
  if(!reasoning.ok){
   return "Offline local guidance unavailable for prompt: no matching local knowledge entries.";
  }
  return "[Offline MTB AI] "+reasoning.formatted_summary();
 }
 std::vector<Capability> probe_capabilities(const std::string& domain,bool npu_hardware_detected)const {
  std::vector<Capability> caps;
  caps.reserve(providers_.size());
  for(const auto* p:providers_){
   if(!p)continue;
   const bool hardware_ok=(p->id()!=Provider::LocalNpu)||npu_hardware_detected;
   caps.push_back({p->id(),true,p->ready()&&hardware_ok,p->supports_task(domain)});
  }
  return caps;
 }
 AiInferenceProvider* find_provider(Provider id)const {
  for(auto* p:providers_)if(p&&p->id()==id)return p;
  return nullptr;
 }
public:
 LocalLearningContext& learning(){return learning_;}
 const LocalLearningContext& learning()const{return learning_;}
 IntelligenceCore& intelligence(){return intelligence_;}
 const IntelligenceCore& intelligence()const{return intelligence_;}
 LocalKnowledgeBase& knowledge(){return intelligence_.knowledge();}
 const LocalKnowledgeBase& knowledge()const{return intelligence_.knowledge();}
 EpisodicMemoryStore& memory(){return intelligence_.memory();}
 const EpisodicMemoryStore& memory()const{return intelligence_.memory();}
 ProviderHealthTracker& health(){return health_;}
 const ProviderHealthTracker& health()const{return health_;}

 void set_tick(std::uint64_t tick){tick_=tick;}
 std::uint64_t tick()const{return tick_;}

 void configure_policy(bool offline_first,bool online_allowed,bool paid_allowed,bool external_data_allowed) {
  offline_first_=offline_first;
  online_allowed_=online_allowed;
  paid_allowed_=paid_allowed;
  external_data_allowed_=external_data_allowed;
 }
 bool register_provider(AiInferenceProvider* provider) {
  if(!provider||provider->id()==Provider::None)return false;
  for(const auto* existing:providers_)if(existing==provider)return false;
  providers_.push_back(provider);
  return true;
 }
 void unregister_provider(AiInferenceProvider* provider) {
  providers_.erase(std::remove(providers_.begin(),providers_.end(),provider),providers_.end());
 }
 void clear_providers(){providers_.clear();}

 ReasoningResult reason(const ReasoningQuery& query)const {
  return intelligence_.reason(query);
 }
 bool learn(const MemoryEpisode& episode,bool promote_verified_knowledge=true) {
  return intelligence_.learn_from_outcome(episode,promote_verified_knowledge);
 }

 AiTaskResponse execute(const AiTaskRequest& request,bool npu_hardware_detected=true,
                        Provider preferred=Provider::None,StudioDomain default_studio=StudioDomain::Shared) {
  AiTaskResponse response;
  if(request.prompt.empty()||request.prompt.size()>16384)return response;
  const StudioDomain target_studio=request.domain.empty()?
      default_studio:studio_from_domain_string(request.domain);
  const auto reasoning=intelligence_.reason(
   {request.prompt,target_studio,false,request.max_context_hits,request.max_context_hits?5u:0u});
  const auto& hits=reasoning.retrieved_knowledge;
  response.context_hits=hits;
  response.warnings=reasoning.warnings;
  response.action_steps=reasoning.action_steps;

  const bool remote_permitted=online_allowed_&&paid_allowed_&&external_data_allowed_&&request.allow_remote;
  const Policy policy{remote_permitted,paid_allowed_,external_data_allowed_};
  auto caps=probe_capabilities(request.domain,npu_hardware_detected);

  // Try local providers first (with immediate per-request fallback across NPU -> GPU -> CPU).
  const auto build=request.max_context_hits?learning_.build_match(request.prompt):std::nullopt;
  std::optional<LocalInferenceEvidence> evidence;
  std::vector<LocalKnowledgeMatch> local_hits;
  for(int attempt=0;attempt<4;++attempt){
   const Provider local_preferred=(preferred!=Provider::Claude)?preferred:Provider::None;
   const Provider chosen=select_resilient(caps,health_,tick_,Policy{false,false,false},local_preferred);
   if(chosen==Provider::None)break;
   AiInferenceProvider* provider=find_provider(chosen);
   if(!provider)break;
   std::string text,prov;
   const bool accepts_evidence=provider->accepts_local_evidence();
   if(accepts_evidence&&!evidence){
    const auto budget=std::min<std::size_t>(request.max_context_hits,3);
    evidence=learning_.recall(request.prompt,target_studio,budget-(build?1u:0u));
    if(build)evidence->references.insert(evidence->references.begin(),*build);
    if(request.max_context_hits)evidence->warnings=reasoning.warnings;
    // Share the caller's reference budget across durable and legacy stores.
    const auto used=evidence->records.size()+evidence->references.size();
    const auto remaining=budget-used;
    local_hits.assign(hits.begin(),hits.begin()+std::min(remaining,hits.size()));
   }
   const bool answered=accepts_evidence?
       provider->execute_local(request,local_hits,*evidence,text,prov):
       provider->execute(request,hits,text,prov);
   if(answered&&!text.empty()){
    if(accepts_evidence){
     for(const auto& ref:evidence->references)response.local_evidence_ids.push_back(ref.entry.id);
     for(const auto& record:evidence->records)response.local_evidence_ids.push_back(record.id);
     response.context_hits=std::move(local_hits);
    }
    health_.record_success(chosen);
    response.ok=true;
    response.provider=chosen;
    response.used_remote=false;
    response.text=std::move(text);
    response.provenance=prov.empty()?"local-provider":std::move(prov);
    for(const auto& h:response.context_hits)intelligence_.knowledge().record_use(h.entry.id);
    // A build-derived answer must never enter the legacy store used by remote fallback.
    if(build&&accepts_evidence&&request.learn_on_success){
     response.warnings.push_back("Build guidance stays local and is not saved as general knowledge.");
    }else if(request.learn_on_success&&!request.learn_entry_id.empty()){
     // A reply is a candidate note. Only explicit outcome reports count as evidence.
     auto& kb=intelligence_.knowledge();
     if(kb.find(request.learn_entry_id)){
      response.warnings.push_back("Skipped saving generated note because the knowledge ID already exists.");
     }else if(!kb.upsert({request.learn_entry_id,request.domain.empty()?"learned":request.domain,
       intelligence_detail::utf8_prefix(request.prompt,128),response.text,{"learned","local"},response.provenance,false,1})){
      response.warnings.push_back("Could not save generated note to local knowledge.");
     }
    }
    return response;
   }
   health_.record_failure(chosen,tick_);
   for(auto& c:caps)if(c.provider==chosen)c.ready=false;
   if(chosen==preferred)preferred=Provider::None;
  }

  // Keep build questions with matching evidence local even on provider failure.
  if(build){
   response.ok=true;
   response.used_offline_fallback=true;
   response.context_hits.clear();
   response.local_evidence_ids.push_back(build->entry.id);
   response.provenance=build->entry.source;
   response.text="[Build history, unverified] "+build->entry.title+"\n"+build->entry.content;
   return response;
  }

  // Only attempt remote provider if explicitly allowed by both project policy and request.
  if(remote_permitted&&!health_.in_cooldown(Provider::Claude,tick_)){
   for(const auto& c:caps){
    if(c.provider==Provider::Claude&&provider_allowed(c,policy)){
     AiInferenceProvider* remote=find_provider(Provider::Claude);
     if(remote){
      std::string text,prov;
      if(remote->execute(request,hits,text,prov)&&!text.empty()){
       health_.record_success(Provider::Claude);
       response.ok=true;
       response.provider=Provider::Claude;
       response.used_remote=true;
       response.text=std::move(text);
       response.provenance=prov.empty()?"remote-claude":std::move(prov);
       return response;
      }
      health_.record_failure(Provider::Claude,tick_);
     }
     break;
    }
   }
  }

  // Deterministic offline reasoning fallback across all five studios.
  if(reasoning.ok){
   response.ok=true;
   response.provider=Provider::None;
   response.used_remote=false;
   response.used_offline_fallback=true;
   response.confidence=reasoning.confidence;
   response.text=synthesize_offline_answer(reasoning);
   const auto selected=std::find_if(hits.begin(),hits.end(),[&](const auto& hit){
    return hit.entry.id==reasoning.primary_entry_id;
   });
   response.provenance=selected==hits.end()?"episodic-memory":selected->entry.provenance;
   for(const auto& h:hits)intelligence_.knowledge().record_use(h.entry.id);
  }
  return response;
 }
};

} // namespace mtb::ai
