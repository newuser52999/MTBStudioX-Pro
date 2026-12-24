#pragma once
#include "../local_ai_runtime.hpp"
#include "ai_research_knowledge_extractor.hpp"

namespace mtb::ai {

struct LocalResearchResult {
 AiTaskResponse response;
 std::vector<std::string> captured_ids;
 std::size_t duplicates=0;
 std::size_t rejected=0;
 std::string diagnostic;
};

// The caller provides a source excerpt in the prompt. Source metadata is a
// lead for independent review. This operation performs no source downloads.
inline LocalResearchResult query_local_research(
    LocalAiRuntime& runtime,const sim_make::AiPolicy& policy,AiTaskRequest request,
    const sim_make::ResearchSource& source,const std::string& retrieved_utc,
    v2::research::ResearchQuarantine& quarantine,bool npu_detected,
    StudioDomain default_studio=StudioDomain::Shared) {
 LocalResearchResult result;
 if(!policy.enabled()||!policy.research_enabled()){
  result.diagnostic="Enable project AI and research before capturing proposals.";
  return result;
 }
 const auto& registered=policy.sources();
 if(source.title.empty()||retrieved_utc.empty()||retrieved_utc.size()>64||
    std::none_of(registered.begin(),registered.end(),[&](const auto& entry){
     return entry.uri==source.uri&&entry.version==source.version&&entry.title==source.title;
    })){
  result.diagnostic="A registered source, title, version and retrieval date are required.";
  return result;
 }
 const auto studio=request.domain.empty()?default_studio:studio_from_domain_string(request.domain);
 if(studio==StudioDomain::Shared&&!request.domain.empty()&&
    v2::learning_detail::normalize(request.domain)!="shared"){
  result.diagnostic="Choose a known studio or Shared before capturing research.";
  return result;
 }
 // Do not mix previous notes into new source material or save unreviewed
 // replies as ordinary notes. Only this explicit operation enters quarantine.
 request.allow_remote=false;
 request.learn_on_success=false;
 request.learn_entry_id.clear();
 request.max_context_hits=0;
 result.response=runtime.execute(request,npu_detected,Provider::None,default_studio);
 const auto& answer=result.response;
 if(!answer.ok||answer.used_remote||answer.used_offline_fallback||answer.provider==Provider::None){
  result.diagnostic="No local model response was available for review.";
  return result;
 }
 v2::research::ResearchSourceContext context;
 context.source_url=source.uri;
 context.source_title=source.title;
 context.source_version=source.version;
 context.retrieved_utc=retrieved_utc;
 context.provider="local";
 context.model_revision=answer.provenance;
 switch(studio){
  case StudioDomain::Game:context.studio_scope="Game";break;
  case StudioDomain::Animation:context.studio_scope="Animation";break;
  case StudioDomain::Movie:context.studio_scope="Movie";break;
  case StudioDomain::Asset3D:context.studio_scope="Asset3D";break;
  case StudioDomain::Simulation:context.studio_scope="Simulation";break;
  case StudioDomain::Shared:context.studio_scope="Shared";break;
 }
 const auto report=v2::research::ResearchKnowledgeExtractor{}.extract(answer.text,context);
 if(report.input_truncated){
  result.diagnostic="Model response exceeds the research extraction limit.";
  ++result.rejected;
  return result;
 }
 result.rejected=report.rejected_empty+report.rejected_oversize+report.rejected_limit;
 for(const auto& proposal:report.candidates){
  auto evidence=v2::research::to_quarantined_evidence(proposal,{});
  evidence.evidence_notes="Local model proposal. Source attribution requires independent review.";
  const auto captured=quarantine.capture_proposal(std::move(evidence));
  if(!captured.accepted)++result.rejected;
  else if(captured.duplicate)++result.duplicates;
  else result.captured_ids.push_back(captured.record_id);
 }
 if(result.captured_ids.empty()&&!result.duplicates)
  result.diagnostic="No complete algorithm sections, formulas or code blocks were captured.";
 return result;
}

} // namespace mtb::ai
