#pragma once
#include "local_llm_provider.hpp"
#include "intelligence/mtb_native_data.hpp"
#include "intelligence/verified_measurement.hpp"
#include <array>
#include <filesystem>
#include <fstream>
#include <memory>

namespace mtb::ai::startup {

struct Preferences {
 bool connect_on_start=false;
 std::string endpoint="http://127.0.0.1:8080";
 std::string model;
 // An empty path always means an independently managed endpoint.
 std::string gguf;

 bool managed()const{return !gguf.empty();}
 bool managed_settings_valid()const {
  std::string host,path;
  std::uint16_t port=0;
  if(!local_llm_detail::parse_loopback_url(endpoint,host,port,path)||!path.empty()||
     host!="127.0.0.1"||port<1024)return false;
  const auto alnum=[](unsigned char c){
   return (c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>='0'&&c<='9');
  };
  if(model.empty()||!alnum(model.front()))return false;
  for(unsigned char c:model)if(!alnum(c)&&c!='-'&&c!='_'&&c!='.')return false;

  // Only drive-absolute Windows filenames. Never allow a command line,
  // network share, device name or alternate data stream in the profile.
  if(gguf.size()<9||gguf.size()>3072||!local_llm_detail::valid_utf8(gguf)||
     !((gguf[0]>='A'&&gguf[0]<='Z')||(gguf[0]>='a'&&gguf[0]<='z'))||
     gguf[1]!=':'||(gguf[2]!='\\'&&gguf[2]!='/'))return false;
  for(std::size_t i=2;i<gguf.size();++i){
   const auto c=static_cast<unsigned char>(gguf[i]);
   if(c<32||c==127||c=='"'||c==':'||c=='|'||c=='<'||c=='>'||c=='?'||c=='*')return false;
  }
  auto ext=gguf.substr(gguf.size()-5);
  for(auto& c:ext)if(c>='A'&&c<='Z')c=static_cast<char>(c+'a'-'A');
  return ext==".gguf";
 }

 LocalLlmConfig config()const {
  LocalLlmConfig cfg;
  cfg.runtime=managed()?LocalModelRuntimeKind::LlamaCpp:LocalModelRuntimeKind::GenericOpenAICompat;
  // The client runs on CPU. The server chooses its own inference hardware.
  cfg.device_provider=Provider::LocalCpu;
  cfg.base_url=endpoint;
  cfg.model_id=model;
  cfg.enabled=true;
  cfg.require_discovered_model=true;
  cfg.discovery_timeout_ms=2000;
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
  return valid_endpoint()&&local_llm_detail::valid_model_id(model)&&model.find_first_not_of(' ')!=std::string::npos&&
         (!managed()||managed_settings_valid());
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
 std::array<char,4097> bytes{};
 input.read(bytes.data(),bytes.size());
 if(!input.eof()||input.bad()||input.gcount()<=0)return ProfileStatus::Invalid;
 std::istringstream lines(std::string(bytes.data(),static_cast<std::size_t>(input.gcount())));
 std::string header,enabled;
 Preferences parsed;
 if(!std::getline(lines,header)||(header!="MTBLOCALAI 1"&&header!="MTBLOCALAI 2")||
    !std::getline(lines,enabled)||(enabled!="0"&&enabled!="1")||
    !std::getline(lines,parsed.endpoint)||!std::getline(lines,parsed.model)||
    (header=="MTBLOCALAI 2"&&(!std::getline(lines,parsed.gguf)||parsed.gguf.empty()))||
    lines.peek()!=std::char_traits<char>::eof()||!parsed.valid())return ProfileStatus::Invalid;
 parsed.connect_on_start=enabled=="1";
 out=std::move(parsed);
 return ProfileStatus::Loaded;
}

inline bool save_profile(const std::filesystem::path& directory,const Preferences& value) {
 if(directory.empty()||!value.valid())return false;
 const auto bytes=std::string(value.managed()?"MTBLOCALAI 2\n":"MTBLOCALAI 1\n")+
                  (value.connect_on_start?"1":"0")+"\n"+value.endpoint+"\n"+value.model+"\n"+
                  (value.managed()?value.gguf+"\n":"");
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
 std::shared_ptr<v2::EnhancedKnowledgeBase> knowledge;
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
  lessons=load_store(directory/"learning.mtblearn",memory);
  knowledge.reset();
  try{
   const auto path=directory/native_data::filename;
   if(std::filesystem::exists(path)){
    auto db=std::make_shared<native_data::Engine>(path);
    auto next=std::make_shared<v2::EnhancedKnowledgeBase>(db);
    reference_count=next->size();
    knowledge=std::move(next);
    references=StoreStatus::Loaded;
   }else{
    references=load_store(directory/"knowledge.mtbknowledge",knowledge);
    reference_count=knowledge?knowledge->size():0;
   }
  }catch(const std::exception&){
   references=StoreStatus::Invalid;
   reference_count=0;
  }
  lesson_count=memory?memory->size():0;
  learning.attach(std::move(memory),knowledge);
  status=provider.probe_models().status;
 }

 void refresh_lessons(const std::shared_ptr<v2::EnhancedEpisodicMemoryStore>& memory) {
  lessons=StoreStatus::Loaded;
  lesson_count=memory->size();
  learning.attach(memory,knowledge);
 }

 // Run on a private snapshot. A project may have other providers registered,
 // but the Local AI window must never forward a question to them.
 AiTaskResponse answer(LocalAiRuntime runtime,const AiTaskRequest& request,StudioDomain domain) {
  if(request.max_context_hits){
   if(const auto field=v2::measurements::question(request.prompt)){
    const auto evidence=learning.recall(request.prompt,domain,request.max_context_hits);
    for(const auto& record:evidence.records){
     if(const auto fact=v2::measurements::read(*field,record)){
      AiTaskResponse answer;
      answer.ok=answer.used_verified_measurement=true;
      answer.text=fact->value;
      answer.provenance="CPU replay, "+fact->unit;
      answer.local_evidence_ids.push_back(record.id);
      return answer;
     }
    }
   }
  }
  runtime.clear_providers();
  runtime.learning()=learning;
  runtime.configure_policy(true,false,false,false);
  runtime.register_provider(&provider);
  auto result=runtime.execute(request,false,Provider::LocalCpu,domain);
  if(result.ok&&!result.used_offline_fallback)return result;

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
