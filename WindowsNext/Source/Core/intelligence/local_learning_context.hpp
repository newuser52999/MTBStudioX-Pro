#pragma once
#include "ai_knowledge_learning.hpp"
#include "../mtb_ai_intelligence.hpp"
#include "build_recall.hpp"
#include <memory>
#include <optional>

namespace mtb::ai {

// Passed only to a local provider. Keep durable records out of AiTaskRequest,
// which may be forwarded to a remote provider on fallback.
struct LocalInferenceEvidence {
 std::vector<std::string> warnings;
 std::vector<v2::KnowledgeMatch> references;
 std::vector<v2::AlgorithmLearningRecord> records;
};

class LocalLearningContext {
 std::filesystem::path builds_;
 std::shared_ptr<const v2::EnhancedEpisodicMemoryStore> store_;
 std::shared_ptr<const v2::EnhancedKnowledgeBase> knowledge_;
 std::optional<v2::HardwareBenchmarkTarget> target_;

 static v2::StudioDomain scope(StudioDomain domain) {
  switch(domain){
   case StudioDomain::Game:return v2::StudioDomain::Game;
   case StudioDomain::Asset3D:return v2::StudioDomain::Asset3D;
   case StudioDomain::Animation:return v2::StudioDomain::Animation;
   case StudioDomain::Movie:return v2::StudioDomain::Movie;
   case StudioDomain::Simulation:return v2::StudioDomain::Simulation;
   default:return v2::StudioDomain::Shared;
  }
 }
public:
 void set_build_history(std::filesystem::path file) {builds_=std::move(file);}
 std::optional<v2::KnowledgeMatch> build_match(const std::string& prompt)const {
  return build_recall::find(builds_,prompt);
 }
 void attach(std::shared_ptr<const v2::EnhancedEpisodicMemoryStore> store,
             std::shared_ptr<const v2::EnhancedKnowledgeBase> knowledge={}) {
  store_=std::move(store);
  knowledge_=std::move(knowledge);
 }
 // Validate both snapshots before replacing either live source.
 bool load(const std::filesystem::path& learning_path,
           const std::filesystem::path& knowledge_path={}) {
  if(learning_path.empty()&&knowledge_path.empty())return false;
  std::shared_ptr<v2::EnhancedEpisodicMemoryStore> next;
  std::shared_ptr<v2::EnhancedKnowledgeBase> references;
  if(!learning_path.empty()){
   next=std::make_shared<v2::EnhancedEpisodicMemoryStore>();
   if(!next->load_from_file_with_backup(learning_path))return false;
  }
  if(!knowledge_path.empty()){
   references=std::make_shared<v2::EnhancedKnowledgeBase>();
   if(!references->load_from_file_with_backup(knowledge_path))return false;
  }
  attach(std::move(next),std::move(references));
  return true;
 }
 void set_hardware_target(std::optional<v2::HardwareBenchmarkTarget> target) {
  target_=std::move(target);
 }
 LocalInferenceEvidence recall(const std::string& prompt,
     StudioDomain studio,std::size_t limit)const {
  if((!store_&&!knowledge_)||!limit||prompt.empty()||prompt.size()>16384)return {};
  // Empty queries mean "all records" to the store. Never browse by accident.
  std::string query;
  // The store stems words during scoring. Stemming here as well changes
  // words like "settings" to "sett" on their second pass.
  std::istringstream words(v2::learning_detail::normalize(prompt));
  std::unordered_set<std::string> seen;
  std::string term;
  while(words>>term){
   if(term.size()<2||intelligence_detail::is_stopword(term)||!seen.insert(term).second)continue;
   if(!query.empty())query+=' ';
   query+=term;
   if(seen.size()==32)break;
  }
  if(query.empty())return {};
  limit=std::min<std::size_t>(3,limit);
  auto fetch=[&](v2::RecallPurpose purpose,std::size_t n){
   if(!store_||!n)return std::vector<v2::AlgorithmLearningRecord>{};
   if(target_)return store_->recall_for_hardware(query,scope(studio),n,false,purpose,*target_);
   return store_->recall(query,scope(studio),n,false,purpose);
  };
  // Reserve one slot for a relevant failure even when many candidates match.
  LocalInferenceEvidence evidence;
  evidence.records=fetch(v2::RecallPurpose::FailureLessons,1);
  limit-=evidence.records.size();
  if(knowledge_&&limit&&!target_){
   evidence.references=knowledge_->search_bm25(query,scope(studio),true,limit,false);
  }
  // Reserve a reference slot while leaving room for experimental outcomes.
  const auto reserved=evidence.references.empty()?0u:1u;
  auto candidates=fetch(v2::RecallPurpose::CandidateAlgorithms,limit-reserved);
  if(evidence.references.size()>limit-candidates.size())
   evidence.references.resize(limit-candidates.size());
  for(auto& candidate:candidates)evidence.records.push_back(std::move(candidate));
  return evidence;
 }
};

} // namespace mtb::ai
