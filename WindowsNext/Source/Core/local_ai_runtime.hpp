#pragma once
#include "npu_detection.hpp"
#include "sim_make_ai_policy.hpp"
#include "../../../integrations/HybridAI/provider_selector.hpp"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace mtb::ai {

struct LocalKnowledgeEntry {
 std::string id;
 std::string domain;
 std::string title;
 std::string summary;
 std::vector<std::string> tags;
 std::string provenance;
 bool verified=true;
 std::uint32_t use_count=0;
};

struct LocalKnowledgeMatch {
 LocalKnowledgeEntry entry;
 double score=0.0;
};

// Bounded, deterministic offline knowledge store with atomic crash-safe
// persistence and FNV-1a integrity verification.
class LocalKnowledgeBase {
 std::vector<LocalKnowledgeEntry> entries_;
 static constexpr std::size_t kMaxEntries=4096;

 static bool valid_entry(const LocalKnowledgeEntry& entry) {
  if(entry.id.empty()||entry.id.size()>128||
     entry.domain.empty()||entry.domain.size()>64||
     entry.title.empty()||entry.title.size()>256||
     entry.summary.empty()||entry.summary.size()>8192||
     entry.provenance.size()>512||entry.tags.size()>32)return false;
  for(const auto& tag:entry.tags){
   if(tag.empty()||tag.size()>64)return false;
  }
  return true;
 }
 static std::vector<std::string> tokenize(const std::string& text) {
  std::vector<std::string> tokens;
  std::string current;
  auto flush=[&](){
   if(!current.empty()){
    if(std::find(tokens.begin(),tokens.end(),current)==tokens.end())tokens.push_back(current);
    current.clear();
   }
  };
  for(unsigned char ch:text){
   if(std::isalnum(ch)){
    current.push_back(static_cast<char>(std::tolower(ch)));
   } else {
    flush();
   }
  }
  flush();
  return tokens;
 }
 static double score_entry(const std::vector<std::string>& query_tokens,
                           const std::string& domain_filter,const LocalKnowledgeEntry& entry) {
  if(!domain_filter.empty()&&entry.domain!=domain_filter)return 0.0;
  std::string corpus=entry.domain+" "+entry.title+" "+entry.summary;
  for(const auto& tag:entry.tags){corpus.push_back(' ');corpus+=tag;}
  const auto entry_tokens=tokenize(corpus);
  if(entry_tokens.empty()||query_tokens.empty())return 0.0;
  std::size_t overlap=0;
  std::size_t tag_hits=0;
  for(const auto& qt:query_tokens){
   if(std::find(entry_tokens.begin(),entry_tokens.end(),qt)!=entry_tokens.end())++overlap;
   for(const auto& tag:entry.tags){
    const auto tag_tokens=tokenize(tag);
    if(std::find(tag_tokens.begin(),tag_tokens.end(),qt)!=tag_tokens.end()){++tag_hits;break;}
   }
  }
  if(overlap==0)return 0.0;
  const double dice=(2.0*static_cast<double>(overlap))/
      static_cast<double>(query_tokens.size()+entry_tokens.size());
  const double boost=(entry.verified?0.15:0.0)+0.05*static_cast<double>(tag_hits);
  return dice+boost;
 }
 static std::string fnv1a64_hex(const std::string& bytes) {
  std::uint64_t hash=14695981039346656037ull;
  for(unsigned char b:bytes){hash^=b;hash*=1099511628211ull;}
  char formatted[32]{};
  std::snprintf(formatted,sizeof(formatted),"%016llx",static_cast<unsigned long long>(hash));
  return formatted;
 }
 static bool replace_file(const std::filesystem::path& from,const std::filesystem::path& to) {
#ifdef _WIN32
  return MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
  std::error_code ec;
  std::filesystem::rename(from,to,ec);
  return !ec;
#endif
 }
public:
 std::size_t size()const{return entries_.size();}
 const std::vector<LocalKnowledgeEntry>& entries()const{return entries_;}
 void clear(){entries_.clear();}

 const LocalKnowledgeEntry* find(const std::string& id)const {
  for(const auto& entry:entries_)if(entry.id==id)return &entry;
  return nullptr;
 }
 bool upsert(const LocalKnowledgeEntry& entry) {
  if(!valid_entry(entry))return false;
  for(auto& existing:entries_){
   if(existing.id==entry.id){
    existing=entry;
    return true;
   }
  }
  if(entries_.size()>=kMaxEntries)return false;
  entries_.push_back(entry);
  return true;
 }
 bool remove(const std::string& id) {
  const auto it=std::find_if(entries_.begin(),entries_.end(),[&](const auto& e){return e.id==id;});
  if(it==entries_.end())return false;
  entries_.erase(it);
  return true;
 }
 void seed_defaults() {
  upsert({"builtin:project-backup-recovery","persistence","Project Backup and Crash Recovery",
   "Use rotating .bak1-.bakN backups, .autosave.mtbx checkpoints, and recover_project_backups before saving over an interrupted workspace.",
   {"backup","recovery","autosave","persistence","crash"},"builtin:mtb-core",true,0});
  upsert({"builtin:offline-ai-routing","ai","Local-First AI Routing and Offline Fallback",
   "Prefer LocalNpu, then LocalGpu, then LocalCpu, and fall back to the deterministic LocalKnowledgeBase when external AI services are offline or unapproved.",
   {"local","offline","npu","gpu","cpu","fallback","ai"},"builtin:mtb-core",true,0});
  upsert({"builtin:asset-integrity","assets","Asset Integrity Validation and Recovery",
   "Validate imported project assets with FNV-1a hashes and recover missing or corrupted assets from verified local search roots.",
   {"asset","integrity","fnv1a64","missing","recovery"},"builtin:mtb-core",true,0});
 }
 std::vector<LocalKnowledgeMatch> search(
     const std::string& query,const std::string& domain_filter={},
     std::size_t max_results=5,bool verified_only=false)const {
  if(max_results==0)return {};
  const auto query_tokens=tokenize(query);
  if(query_tokens.empty())return {};
  std::vector<LocalKnowledgeMatch> matches;
  for(const auto& entry:entries_){
   if(verified_only&&!entry.verified)continue;
   const double score=score_entry(query_tokens,domain_filter,entry);
   if(score>0.0)matches.push_back({entry,score});
  }
  std::sort(matches.begin(),matches.end(),[](const LocalKnowledgeMatch& a,const LocalKnowledgeMatch& b){
   if(a.score!=b.score)return a.score>b.score;
   return a.entry.id<b.entry.id;
  });
  if(matches.size()>max_results)matches.resize(max_results);
  return matches;
 }
 bool record_use(const std::string& id) {
  for(auto& entry:entries_){
   if(entry.id==id){
    if(entry.use_count<UINT32_MAX)++entry.use_count;
    return true;
   }
  }
  return false;
 }
 bool save_to_stream(std::ostream& out)const {
  if(entries_.size()>kMaxEntries)return false;
  std::ostringstream body;
  body<<entries_.size()<<'\n';
  for(const auto& e:entries_){
   if(!valid_entry(e))return false;
   body<<std::quoted(e.id)<<' '<<std::quoted(e.domain)<<' '<<std::quoted(e.title)<<' '
       <<std::quoted(e.summary)<<' '<<std::quoted(e.provenance)<<' '
       <<int(e.verified)<<' '<<e.use_count<<' '<<e.tags.size()<<'\n';
   for(const auto& tag:e.tags)body<<std::quoted(tag)<<' ';
   body<<'\n';
  }
  const std::string payload=body.str();
  out<<"MTBLOCALAI 1 "<<fnv1a64_hex(payload)<<'\n'<<payload;
  return static_cast<bool>(out);
 }
 bool load_from_stream(std::istream& in) {
  std::string magic,checksum;
  unsigned version=0;
  if(!(in>>magic>>version>>checksum)||magic!="MTBLOCALAI"||version!=1||checksum.size()!=16)return false;
  std::string remainder;
  {
   std::string line;
   std::getline(in,line);
   std::ostringstream rest;
   rest<<in.rdbuf();
   remainder=rest.str();
  }
  if(fnv1a64_hex(remainder)!=checksum)return false;
  std::istringstream body(remainder);
  std::size_t count=0;
  if(!(body>>count)||count>kMaxEntries)return false;
  std::vector<LocalKnowledgeEntry> next;
  next.reserve(count);
  std::unordered_set<std::string> seen;
  for(std::size_t i=0;i<count;++i){
   LocalKnowledgeEntry e;
   int verified=0;
   std::size_t tag_count=0;
   if(!(body>>std::quoted(e.id)>>std::quoted(e.domain)>>std::quoted(e.title)
             >>std::quoted(e.summary)>>std::quoted(e.provenance)
             >>verified>>e.use_count>>tag_count)||
      (verified!=0&&verified!=1)||tag_count>32)return false;
   e.verified=(verified!=0);
   e.tags.resize(tag_count);
   for(std::size_t t=0;t<tag_count;++t){
    if(!(body>>std::quoted(e.tags[t])))return false;
   }
   if(!valid_entry(e)||!seen.insert(e.id).second)return false;
   next.push_back(std::move(e));
  }
  body>>std::ws;
  if(!body.eof())return false;
  entries_=std::move(next);
  return true;
 }
 bool save_to_file(const std::filesystem::path& path)const {
  if(path.empty())return false;
  std::error_code ec;
  const auto parent=path.parent_path();
  if(!parent.empty()){
   std::filesystem::create_directories(parent,ec);
   if(ec)return false;
  }
  auto temp=path;temp+=".tmp";
  auto bak=path;bak+=".bak";
  std::filesystem::remove(temp,ec);ec.clear();
  {
   std::ofstream out(temp,std::ios::binary|std::ios::trunc);
   if(!out||!out.is_open()||!save_to_stream(out))return false;
   out.flush();
   const bool flushed=static_cast<bool>(out);
   out.close();
   if(!flushed||out.fail()){std::filesystem::remove(temp,ec);return false;}
  }
  const auto temp_sz=std::filesystem::file_size(temp,ec);
  if(ec||temp_sz==0){std::filesystem::remove(temp,ec);return false;}
  if(std::filesystem::exists(path,ec)&&!ec&&std::filesystem::is_regular_file(path,ec)&&!ec){
   std::filesystem::copy_file(path,bak,std::filesystem::copy_options::overwrite_existing,ec);
   if(ec){std::filesystem::remove(temp,ec);return false;}
  }
  if(!replace_file(temp,path)){
   std::filesystem::permissions(temp,std::filesystem::perms::owner_write,std::filesystem::perm_options::add,ec);
   ec.clear();
   std::filesystem::remove(temp,ec);
   return false;
  }
  return true;
 }
 bool load_from_file(const std::filesystem::path& path,std::uintmax_t max_bytes=16ull*1024ull*1024ull) {
  if(path.empty()||!max_bytes)return false;
  std::error_code ec;
  if(!std::filesystem::is_regular_file(path,ec)||ec)return false;
  const auto sz=std::filesystem::file_size(path,ec);
  if(ec||sz==0||sz>max_bytes)return false;
  std::ifstream in(path,std::ios::binary);
  if(!in||!in.is_open())return false;
  return load_from_stream(in);
 }
 bool load_from_file_with_backup(const std::filesystem::path& path,std::uintmax_t max_bytes=16ull*1024ull*1024ull) {
  if(load_from_file(path,max_bytes))return true;
  auto bak=path;bak+=".bak";
  return load_from_file(bak,max_bytes);
 }
};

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
 std::string text;
 std::string provenance;
 std::vector<LocalKnowledgeMatch> context_hits;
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
};

// Local-first MTB AI orchestrator. Prioritizes local hardware/model providers
// (NPU -> GPU -> CPU), tracks provider health cooldowns, enforces offline and
// explicit remote-consent rules, and degrades cleanly to deterministic offline
// knowledge synthesis when external AI services are disabled or unreachable.
class LocalAiRuntime {
 std::vector<AiInferenceProvider*> providers_;
 LocalKnowledgeBase knowledge_;
 ProviderHealthTracker health_{2,30};
 bool offline_first_=true;
 bool online_allowed_=false;
 bool paid_allowed_=false;
 bool external_data_allowed_=false;
 std::uint64_t tick_=0;

 static std::string synthesize_offline_answer(const AiTaskRequest& request,
                                            const std::vector<LocalKnowledgeMatch>& hits) {
  if(hits.empty()){
   return "Offline local guidance unavailable for prompt: no matching local knowledge entries.";
  }
  std::ostringstream out;
  out<<"[Offline MTB AI] "<<hits.front().entry.title<<": "<<hits.front().entry.summary;
  for(std::size_t i=1;i<hits.size();++i){
   out<<" | Related ("<<hits[i].entry.title<<"): "<<hits[i].entry.summary;
  }
  (void)request;
  return out.str();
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
 LocalAiRuntime(){knowledge_.seed_defaults();}

 LocalKnowledgeBase& knowledge(){return knowledge_;}
 const LocalKnowledgeBase& knowledge()const{return knowledge_;}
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
 void clear_providers(){providers_.clear();}

 AiTaskResponse execute(const AiTaskRequest& request,bool npu_hardware_detected=true,
                        Provider preferred=Provider::None) {
  AiTaskResponse response;
  if(request.prompt.empty()||request.prompt.size()>16384)return response;
  const auto hits=knowledge_.search(request.prompt,request.domain,request.max_context_hits,false);
  response.context_hits=hits;

  const bool remote_permitted=online_allowed_&&paid_allowed_&&external_data_allowed_&&request.allow_remote;
  const Policy policy{remote_permitted,paid_allowed_,external_data_allowed_};
  auto caps=probe_capabilities(request.domain,npu_hardware_detected);

  // Try local providers first (with immediate per-request fallback across NPU -> GPU -> CPU).
  for(int attempt=0;attempt<4;++attempt){
   const Provider local_preferred=(preferred!=Provider::Claude)?preferred:Provider::None;
   const Provider chosen=select_resilient(caps,health_,tick_,Policy{false,false,false},local_preferred);
   if(chosen==Provider::None)break;
   AiInferenceProvider* provider=find_provider(chosen);
   if(!provider)break;
   std::string text,prov;
   if(provider->execute(request,hits,text,prov)&&!text.empty()){
    health_.record_success(chosen);
    response.ok=true;
    response.provider=chosen;
    response.used_remote=false;
    response.text=std::move(text);
    response.provenance=prov.empty()?"local-provider":std::move(prov);
    for(const auto& h:hits)knowledge_.record_use(h.entry.id);
    if(request.learn_on_success&&!request.learn_entry_id.empty()){
     knowledge_.upsert({request.learn_entry_id,request.domain.empty()?"learned":request.domain,
      request.prompt.substr(0,128),response.text,{"learned","local"},response.provenance,false,1});
    }
    return response;
   }
   health_.record_failure(chosen,tick_);
   for(auto& c:caps)if(c.provider==chosen)c.ready=false;
   if(chosen==preferred)preferred=Provider::None;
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

  // Deterministic offline fallback so MTB AI continues operating without external AI services.
  if(!hits.empty()){
   response.ok=true;
   response.provider=Provider::None;
   response.used_remote=false;
   response.used_offline_fallback=true;
   response.text=synthesize_offline_answer(request,hits);
   response.provenance=hits.front().entry.provenance;
   for(const auto& h:hits)knowledge_.record_use(h.entry.id);
  }
  return response;
 }
};

} // namespace mtb::ai
