#pragma once
#include "local_llm_provider.hpp"
#include <array>
#include <filesystem>
#include <fstream>
#include <memory>

namespace mtb::ai::startup {

struct Preferences {
 bool connect_on_start=false;
 std::string endpoint="http://127.0.0.1:8080";
 std::string model;

 bool offline_only()const {return model=="@offline";}

 LocalLlmConfig config()const {
  LocalLlmConfig cfg;
  cfg.runtime=LocalModelRuntimeKind::GenericOpenAICompat;
  // The client runs on CPU. The server chooses its own inference hardware.
  cfg.device_provider=Provider::LocalCpu;
  cfg.base_url=endpoint;
  cfg.model_id=model;
  cfg.enabled=!offline_only();
  cfg.require_discovered_model=true;
  cfg.timeout_ms=30000;
  cfg.max_tokens=256;
  return cfg;
 }
 bool valid_endpoint()const {
  std::string host,path;
  std::uint16_t port=0;
  return local_llm_detail::parse_loopback_url(endpoint,host,port,path)&&path.empty();
 }
 bool valid()const {
  return valid_endpoint()&&local_llm_detail::valid_model_id(model)&&model.find_first_not_of(' ')!=std::string::npos;
 }
};

enum class ProfileStatus { Missing, Invalid, Loaded };

// The startup switch is never recovered from a backup. An unreadable profile
// must not cause an unsolicited connection.
inline ProfileStatus read_profile(const std::filesystem::path& directory,Preferences& out) {
 out=Preferences{};
 if(directory.empty())return ProfileStatus::Invalid;
 const auto file=directory/"connection.cfg";
 std::error_code ec;
 if(!std::filesystem::exists(file,ec))return ec?ProfileStatus::Invalid:ProfileStatus::Missing;
 if(!std::filesystem::is_regular_file(file,ec)||ec)return ProfileStatus::Invalid;
 std::ifstream input(file,std::ios::binary);
 std::array<char,1025> bytes{};
 input.read(bytes.data(),bytes.size());
 if(!input.eof()||input.bad()||input.gcount()<=0)return ProfileStatus::Invalid;
 std::istringstream lines(std::string(bytes.data(),static_cast<std::size_t>(input.gcount())));
 std::string header,enabled;
 Preferences parsed;
 if(!std::getline(lines,header)||header!="MTBLOCALAI 1"||
    !std::getline(lines,enabled)||(enabled!="0"&&enabled!="1")||
    !std::getline(lines,parsed.endpoint)||!std::getline(lines,parsed.model)||
    lines.peek()!=std::char_traits<char>::eof()||!parsed.valid())return ProfileStatus::Invalid;
 parsed.connect_on_start=enabled=="1";
 out=std::move(parsed);
 return ProfileStatus::Loaded;
}

inline bool save_profile(const std::filesystem::path& directory,const Preferences& value) {
 if(directory.empty()||!value.valid())return false;
 const auto bytes=std::string("MTBLOCALAI 1\n")+(value.connect_on_start?"1":"0")+"\n"+
                  value.endpoint+"\n"+value.model+"\n";
 return v2::learning_detail::atomic_write(directory/"connection.cfg",bytes);
}

enum class StoreStatus { Missing, Loaded, Recovered, Invalid };
template<class Store>
inline StoreStatus load_store(const std::filesystem::path& file,std::shared_ptr<Store>& store) {
 store.reset();
 auto backup=file;
 backup+=".bak";
 std::error_code ec;
 if(!std::filesystem::exists(file,ec)&&!ec&&!std::filesystem::exists(backup,ec)&&!ec)
  return StoreStatus::Missing;
 auto next=std::make_shared<Store>();
 if(next->load_from_file(file)){
  store=std::move(next);
  return StoreStatus::Loaded;
 }
 if(next->load_from_file(backup)){
  store=std::move(next);
  return StoreStatus::Recovered;
 }
 return StoreStatus::Invalid;
}

// A worker builds the connection without touching the active project or HWNDs.
// Keep it alive for as long as the runtime holds its provider pointer.
struct Connection {
 Preferences preferences;
 LocalLlmProvider provider;
 LocalLearningContext learning;
 StoreStatus lessons=StoreStatus::Missing,references=StoreStatus::Missing;
 std::size_t lesson_count=0,reference_count=0;
 LocalModelProbeStatus status=LocalModelProbeStatus::Disabled;
 explicit Connection(const Preferences& value,LocalHttpExchangeFn exchange={})
  :preferences(value),provider(value.config(),std::move(exchange)){}
 Connection(const Connection&)=delete;
 Connection& operator=(const Connection&)=delete;

 void open(const std::filesystem::path& directory) {
  if(directory.empty()||!preferences.valid()){
   status=LocalModelProbeStatus::InvalidConfig;
   return;
  }
  std::shared_ptr<v2::EnhancedEpisodicMemoryStore> memory;
  std::shared_ptr<v2::EnhancedKnowledgeBase> knowledge;
  lessons=load_store(directory/"learning.mtblearn",memory);
  references=load_store(directory/"knowledge.mtbknowledge",knowledge);
  lesson_count=memory?memory->size():0;
  reference_count=knowledge?knowledge->size():0;
  learning.set_build_history(directory/"build_lessons.tsv");
  learning.attach(std::move(memory),std::move(knowledge));
  status=preferences.offline_only()?LocalModelProbeStatus::Disabled:provider.probe_models().status;
 }

 // Run on a private snapshot. A project may have other providers registered,
 // but the Local AI window must never forward a question to them.
 AiTaskResponse answer(LocalAiRuntime runtime,const AiTaskRequest& request,StudioDomain domain) {
  runtime.clear_providers();
  runtime.learning()=learning;
  runtime.configure_policy(true,false,false,false);
  runtime.register_provider(&provider);
  auto result=runtime.execute(request,false,Provider::LocalCpu,domain);
  if(result.ok&&(!result.used_offline_fallback||!result.local_evidence_ids.empty()))return result;

  // Without a model, prefer an attributed excerpt to generic built-in advice.
  const auto evidence=learning.recall(request.prompt,domain,request.max_context_hits);
  for(const auto& ref:evidence.references){
   const auto& entry=ref.entry;
   if(!entry.verified||entry.source.empty())continue;
   AiTaskResponse excerpt;
   excerpt.ok=true;
   excerpt.used_offline_fallback=true;
   excerpt.provenance=entry.source;
   excerpt.local_evidence_ids.push_back(entry.id);
   excerpt.text="[Saved reference] "+entry.title+"\n"+entry.content;
   return excerpt;
  }
  return result;
 }
};

} // namespace mtb::ai::startup
