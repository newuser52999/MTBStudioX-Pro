#pragma once
#include "sim_make_engine_registry.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <unordered_map>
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

enum class StudioDomain : std::uint8_t {
 Shared,
 Game,
 Asset3D,
 Animation,
 Movie,
 Simulation
};

inline const char* studio_domain_name(StudioDomain studio) {
 switch(studio){
  case StudioDomain::Shared:return "shared";
  case StudioDomain::Game:return "game";
  case StudioDomain::Asset3D:return "asset3d";
  case StudioDomain::Animation:return "animation";
  case StudioDomain::Movie:return "movie";
  case StudioDomain::Simulation:return "simulation";
 }
 return "shared";
}

inline StudioDomain studio_from_engine(sim_make::EngineId engine) {
 switch(engine){
  case sim_make::EngineId::Fighting:
  case sim_make::EngineId::Platformer:
  case sim_make::EngineId::SurvivalHorror:
   return StudioDomain::Game;
  case sim_make::EngineId::TransportTycoon:
   return StudioDomain::Simulation;
 }
 return StudioDomain::Shared;
}

inline StudioDomain studio_from_domain_string(const std::string& domain) {
 std::string lower;
 lower.reserve(domain.size());
 for(unsigned char ch:domain)lower.push_back(static_cast<char>(std::tolower(ch)));
 if(lower=="game"||lower=="fighting"||lower=="platformer"||lower=="horror"||lower=="survivalhorror")
  return StudioDomain::Game;
 if(lower=="asset3d"||lower=="3d"||lower=="mesh"||lower=="assets")return StudioDomain::Asset3D;
 if(lower=="animation"||lower=="skeleton"||lower=="rig")return StudioDomain::Animation;
 if(lower=="movie"||lower=="timeline"||lower=="video"||lower=="audio")return StudioDomain::Movie;
 if(lower=="simulation"||lower=="sim"||lower=="sim_make"||lower=="transport")return StudioDomain::Simulation;
 return StudioDomain::Shared;
}

inline double studio_transfer_weight(StudioDomain source,StudioDomain target) {
 if(source==target)return 1.0;
 if(source==StudioDomain::Shared||target==StudioDomain::Shared)return 0.85;
 auto pair_matches=[&](StudioDomain a,StudioDomain b){
  return (source==a&&target==b)||(source==b&&target==a);
 };
 if(pair_matches(StudioDomain::Asset3D,StudioDomain::Animation)||
    pair_matches(StudioDomain::Asset3D,StudioDomain::Game)||
    pair_matches(StudioDomain::Animation,StudioDomain::Game)||
    pair_matches(StudioDomain::Animation,StudioDomain::Movie)||
    pair_matches(StudioDomain::Asset3D,StudioDomain::Simulation)||
    pair_matches(StudioDomain::Game,StudioDomain::Movie)){
  return 0.65;
 }
 return 0.40;
}

namespace intelligence_detail {
inline std::string utf8_prefix(const std::string& value,std::size_t limit) {
 if(value.size()<=limit)return value;
 while(limit>0&&(static_cast<unsigned char>(value[limit])&0xc0)==0x80)--limit;
 return value.substr(0,limit);
}

inline std::string fnv1a64_hex(const std::string& bytes) {
 std::uint64_t hash=14695981039346656037ull;
 for(unsigned char b:bytes){hash^=b;hash*=1099511628211ull;}
 char formatted[32]{};
 std::snprintf(formatted,sizeof(formatted),"%016llx",static_cast<unsigned long long>(hash));
 return formatted;
}
inline bool replace_file(const std::filesystem::path& from,const std::filesystem::path& to) {
#ifdef _WIN32
 return MoveFileExW(from.c_str(),to.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
#else
 std::error_code ec;
 std::filesystem::rename(from,to,ec);
 return !ec;
#endif
}
inline bool is_stopword(const std::string& token) {
 return token=="a"||token=="an"||token=="the"||token=="and"||token=="or"||
        token=="for"||token=="to"||token=="of"||token=="in"||token=="on"||
        token=="with"||token=="is"||token=="are"||token=="how"||token=="what"||
        token=="when"||token=="does"||token=="do"||token=="can"||token=="use";
}
inline std::string normalize_token(std::string token) {
 if(token.size()>4&&token.compare(token.size()-3,3,"ies")==0){
  token.replace(token.size()-3,3,"y");
 } else if(token.size()>4&&token.compare(token.size()-3,3,"ing")==0){
  token.erase(token.size()-3);
 } else if(token.size()>3&&token.back()=='s'&&token[token.size()-2]!='s'){
  token.pop_back();
 }
 return token;
}
inline std::vector<std::string> tokenize_terms(const std::string& text) {
 std::vector<std::string> tokens;
 std::string current;
 auto flush=[&](){
  if(current.empty())return;
  std::string norm=normalize_token(std::move(current));
  current.clear();
  if(norm.empty()||is_stopword(norm))return;
  if(std::find(tokens.begin(),tokens.end(),norm)==tokens.end())tokens.push_back(std::move(norm));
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
inline bool save_checksummed_file(const std::filesystem::path& path,const std::string& header,
                                  const std::string& payload) {
 if(path.empty())return false;
 std::error_code ec;
 const auto parent=path.parent_path();
 if(!parent.empty()){
  std::filesystem::create_directories(parent,ec);
  if(ec)return false;
 }
 auto temp=path;temp+=".tmp";
 auto bak=path;bak+=".bak";
 std::filesystem::permissions(temp,std::filesystem::perms::owner_write,std::filesystem::perm_options::add,ec);
 ec.clear();
 std::filesystem::remove(temp,ec);
 ec.clear();
 {
  std::ofstream out(temp,std::ios::binary|std::ios::trunc);
  if(!out||!out.is_open())return false;
  out<<header<<' '<<fnv1a64_hex(payload)<<'\n'<<payload;
  out.flush();
  const bool flushed=static_cast<bool>(out);
  out.close();
  if(!flushed||out.fail()){std::filesystem::remove(temp,ec);return false;}
 }
 const auto sz=std::filesystem::file_size(temp,ec);
 if(ec||sz==0){std::filesystem::remove(temp,ec);return false;}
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
inline bool read_checksummed_file(const std::filesystem::path& path,const std::string& expected_magic,
                                  unsigned expected_version,std::string& payload_out,
                                  std::uintmax_t max_bytes=16ull*1024ull*1024ull) {
 if(path.empty()||!max_bytes)return false;
 std::error_code ec;
 if(!std::filesystem::is_regular_file(path,ec)||ec)return false;
 const auto sz=std::filesystem::file_size(path,ec);
 if(ec||sz==0||sz>max_bytes)return false;
 std::ifstream in(path,std::ios::binary);
 if(!in||!in.is_open())return false;
 std::string magic,checksum;
 unsigned version=0;
 if(!(in>>magic>>version>>checksum)||magic!=expected_magic||
    version!=expected_version||checksum.size()!=16)return false;
 std::string line;
 std::getline(in,line);
 std::ostringstream rest;
 rest<<in.rdbuf();
 std::string payload=rest.str();
 if(fnv1a64_hex(payload)!=checksum)return false;
 payload_out=std::move(payload);
 return true;
}
} // namespace intelligence_detail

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

// Bounded, deterministic offline knowledge store with IDF-weighted lexical
// retrieval, cross-studio affinity, and atomic FNV-1a verified persistence.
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
 static std::vector<std::string> entry_corpus_terms(const LocalKnowledgeEntry& entry) {
  std::string corpus=entry.domain+" "+entry.title+" "+entry.summary;
  for(const auto& tag:entry.tags){corpus.push_back(' ');corpus+=tag;}
  return intelligence_detail::tokenize_terms(corpus);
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
   if(existing.id==entry.id){existing=entry;return true;}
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
  upsert({"builtin:project-backup-recovery","shared","Project Backup and Crash Recovery",
   "Use rotating .bak1-.bakN backups, .autosave.mtbx checkpoints, and recover_project_backups before saving over an interrupted workspace.",
   {"backup","recovery","autosave","persistence","crash"},"builtin:mtb-core",true,0});
  upsert({"builtin:offline-ai-routing","shared","Local-First AI Routing and Offline Fallback",
   "Prefer LocalNpu, then LocalGpu, then LocalCpu, and fall back to LocalKnowledgeBase and episodic reasoning when external AI services are offline.",
   {"local","offline","npu","gpu","cpu","fallback","ai"},"builtin:mtb-core",true,0});
  upsert({"builtin:asset-integrity","shared","Asset Integrity Validation and Recovery",
   "Validate imported project assets with FNV-1a hashes and recover missing or corrupted assets from verified local search roots.",
   {"asset","integrity","fnv1a64","missing","recovery"},"builtin:mtb-core",true,0});
  upsert({"builtin:game-combat-runtime","game","Game Studio — Stage and Combat Runtime",
   "Drive Fighting, Platformer, and Survival Horror scenes through deterministic physics bridges, checkpoint respawn, and bounded frame budgets.",
   {"game","fighting","platformer","horror","stage","physics","checkpoint"},"builtin:mtb-core",true,0});
  upsert({"builtin:asset3d-geometry-budget","asset3d","3D Asset Studio — Geometry Staging and Budget",
   "Stage GLB and mesh assets with content hashes, bounded memory budgets, and shared asset registry provenance before assigning to Game or Animation.",
   {"asset3d","mesh","glb","geometry","budget","lod","staging"},"builtin:mtb-core",true,0});
  upsert({"builtin:animation-skeleton-pose","animation","Animation Studio — Skeleton and Playback Persistence",
   "Validate bone hierarchy parents, finite transforms, and normalized playback state before binding character animations into Game or Movie.",
   {"animation","skeleton","bone","pose","playback","character"},"builtin:mtb-core",true,0});
  upsert({"builtin:movie-timeline-sync","movie","Movie Studio — Timeline Audio and Video Sync",
   "Align video, audio, image, and subtitle clips on MediaTimeline with sample-accurate mixer sinks and verified media asset references.",
   {"movie","timeline","video","audio","subtitle","sync","render"},"builtin:mtb-core",true,0});
  upsert({"builtin:simulation-transit-policy","simulation","Simulation Studio — SIM MAKE World and Economy",
   "Keep SIM MAKE simulation deterministic with validated world transit graphs, engine registry policies, and non-blocking background asset imports.",
   {"simulation","sim_make","transit","economy","world","deterministic"},"builtin:mtb-core",true,0});
 }
 std::vector<LocalKnowledgeMatch> search(
     const std::string& query,const std::string& domain_filter={},
     std::size_t max_results=5,bool verified_only=false)const {
  return search_for_studio(query,
   domain_filter.empty()?StudioDomain::Shared:studio_from_domain_string(domain_filter),
   !domain_filter.empty(),max_results,verified_only);
 }
 std::vector<LocalKnowledgeMatch> search_for_studio(
     const std::string& query,StudioDomain target_studio,bool strict_domain_filter=false,
     std::size_t max_results=5,bool verified_only=false)const {
  if(max_results==0||entries_.empty())return {};
  const auto query_terms=intelligence_detail::tokenize_terms(query);
  if(query_terms.empty())return {};

  std::unordered_map<std::string,std::size_t> doc_freq;
  std::vector<std::vector<std::string>> doc_terms(entries_.size());
  for(std::size_t i=0;i<entries_.size();++i){
   doc_terms[i]=entry_corpus_terms(entries_[i]);
   for(const auto& term:doc_terms[i])++doc_freq[term];
  }

  std::vector<LocalKnowledgeMatch> matches;
  const double total_docs=static_cast<double>(entries_.size());
  for(std::size_t i=0;i<entries_.size();++i){
   const auto& entry=entries_[i];
   if(verified_only&&!entry.verified)continue;
   const StudioDomain entry_studio=studio_from_domain_string(entry.domain);
   if(strict_domain_filter&&entry_studio!=target_studio&&entry_studio!=StudioDomain::Shared)continue;
   const auto& terms=doc_terms[i];
   if(terms.empty())continue;

   double idf_sum=0.0;
   double idf_norm=0.0;
   std::size_t tag_hits=0;
   for(const auto& qt:query_terms){
    const auto df_it=doc_freq.find(qt);
    const double df=df_it==doc_freq.end()?0.0:static_cast<double>(df_it->second);
    const double idf=std::log(1.0+(total_docs+0.5)/(df+0.5));
    idf_norm+=idf;
    if(std::find(terms.begin(),terms.end(),qt)!=terms.end())idf_sum+=idf;
    for(const auto& tag:entry.tags){
     const auto tag_terms=intelligence_detail::tokenize_terms(tag);
     if(std::find(tag_terms.begin(),tag_terms.end(),qt)!=tag_terms.end()){++tag_hits;break;}
    }
   }
   if(idf_sum<=0.0)continue;
   const double relevance=idf_norm>0.0?(idf_sum/idf_norm):0.0;
   const double studio_weight=studio_transfer_weight(entry_studio,target_studio);
   const double boost=(entry.verified?0.15:0.0)+0.06*static_cast<double>(tag_hits);
   const double score=(relevance*studio_weight)+boost;
   matches.push_back({entry,score});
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
  out<<"MTBLOCALAI 1 "<<intelligence_detail::fnv1a64_hex(payload)<<'\n'<<payload;
  return static_cast<bool>(out);
 }
 bool load_from_stream(std::istream& in) {
  std::string magic,checksum;
  unsigned version=0;
  if(!(in>>magic>>version>>checksum)||magic!="MTBLOCALAI"||version!=1||checksum.size()!=16)return false;
  std::string line;
  std::getline(in,line);
  std::ostringstream rest;
  rest<<in.rdbuf();
  const std::string remainder=rest.str();
  if(intelligence_detail::fnv1a64_hex(remainder)!=checksum)return false;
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
  return intelligence_detail::save_checksummed_file(path,"MTBLOCALAI 1",body.str());
 }
 bool load_from_file(const std::filesystem::path& path,std::uintmax_t max_bytes=16ull*1024ull*1024ull) {
  std::string payload;
  if(!intelligence_detail::read_checksummed_file(path,"MTBLOCALAI",1,payload,max_bytes))return false;
  std::istringstream wrapped("MTBLOCALAI 1 "+intelligence_detail::fnv1a64_hex(payload)+"\n"+payload);
  return load_from_stream(wrapped);
 }
 bool load_from_file_with_backup(const std::filesystem::path& path,
                                 std::uintmax_t max_bytes=16ull*1024ull*1024ull) {
  if(load_from_file(path,max_bytes))return true;
  auto bak=path;bak+=".bak";
  return load_from_file(bak,max_bytes);
 }
};

enum class EpisodeOutcome : std::uint8_t { Succeeded, Partial, Failed };

struct MemoryEpisode {
 std::string id;
 StudioDomain studio=StudioDomain::Shared;
 std::string goal;
 std::string strategy;
 EpisodeOutcome outcome=EpisodeOutcome::Succeeded;
 std::string lesson;
 std::vector<std::string> tags;
 double quality_score=1.0;
 std::uint64_t tick=0;
 std::string superseded_by;

 // Older LocalAiRuntime builds saved every generated reply with this exact
 // signature. Preserve it for inspection without counting it as an experiment.
 bool legacy_generated_reply()const {
  return outcome==EpisodeOutcome::Succeeded&&quality_score==0.85&&
         tags.size()==2&&tags[0]=="learned"&&tags[1]=="local"&&
         superseded_by.empty()&&id==strategy+":ep";
 }
};

struct StrategyTrackRecord {
 std::string strategy;
 std::size_t successes=0;
 std::size_t partials=0;
 std::size_t failures=0;
 double average_quality=0.0;
 bool known_pitfall=false;
 std::string superseded_by;
 std::vector<std::string> failure_lessons;
 std::vector<StudioDomain> proven_studios;
 double empirical_score()const {
  const double total=static_cast<double>(successes+partials+failures);
  if(total<=0.0)return 0.5;
  const double rate=(static_cast<double>(successes)+0.5*static_cast<double>(partials))/total;
  return std::max(0.0,std::min(1.0,0.65*rate+0.35*average_quality));
 }
};

// Bounded episodic experience memory that turns past successes and failures
// across all five studios into usable evidence and pitfall warnings.
class EpisodicMemoryStore {
 std::vector<MemoryEpisode> episodes_;
 static constexpr std::size_t kMaxEpisodes=4096;

 static bool valid_episode(const MemoryEpisode& ep) {
  if(ep.id.empty()||ep.id.size()>128||
     static_cast<unsigned>(ep.studio)>static_cast<unsigned>(StudioDomain::Simulation)||
     ep.goal.empty()||ep.goal.size()>512||
     ep.strategy.empty()||ep.strategy.size()>256||
     static_cast<unsigned>(ep.outcome)>static_cast<unsigned>(EpisodeOutcome::Failed)||
     ep.lesson.empty()||ep.lesson.size()>2048||
     ep.superseded_by.size()>256||ep.tags.size()>32||
     !std::isfinite(ep.quality_score)||ep.quality_score<0.0||ep.quality_score>1.0)return false;
  for(const auto& tag:ep.tags)if(tag.empty()||tag.size()>64)return false;
  return true;
 }
public:
 std::size_t size()const{return episodes_.size();}
 const std::vector<MemoryEpisode>& episodes()const{return episodes_;}
 void clear(){episodes_.clear();}

 bool record(const MemoryEpisode& ep) {
  if(!valid_episode(ep))return false;
  for(auto& existing:episodes_){
   if(existing.id==ep.id){existing=ep;return true;}
  }
  if(episodes_.size()>=kMaxEpisodes)return false;
  episodes_.push_back(ep);
  return true;
 }
 const MemoryEpisode* find(const std::string& id)const {
  for(const auto& ep:episodes_)if(ep.id==id)return &ep;
  return nullptr;
 }
 StrategyTrackRecord track_record(const std::string& strategy,StudioDomain target_studio=StudioDomain::Shared)const {
  StrategyTrackRecord record;
  record.strategy=strategy;
  double weighted_quality=0.0;
  double total_weight=0.0;
  for(const auto& ep:episodes_){
   if(ep.strategy!=strategy||ep.legacy_generated_reply())continue;
   const double w=studio_transfer_weight(ep.studio,target_studio);
   if(ep.outcome==EpisodeOutcome::Succeeded){
    ++record.successes;
    if(std::find(record.proven_studios.begin(),record.proven_studios.end(),ep.studio)==record.proven_studios.end())
     record.proven_studios.push_back(ep.studio);
   } else if(ep.outcome==EpisodeOutcome::Partial){
    ++record.partials;
   } else {
    ++record.failures;
    record.failure_lessons.push_back(ep.lesson);
   }
   if(!ep.superseded_by.empty())record.superseded_by=ep.superseded_by;
   weighted_quality+=ep.quality_score*w;
   total_weight+=w;
  }
  if(total_weight>0.0)record.average_quality=weighted_quality/total_weight;
  record.known_pitfall=(record.failures>record.successes)||!record.superseded_by.empty();
  return record;
 }
 std::vector<MemoryEpisode> recall(
     const std::string& query,StudioDomain target_studio,std::size_t max_results=5)const {
  if(max_results==0||episodes_.empty())return {};
  const auto qterms=intelligence_detail::tokenize_terms(query);
  if(qterms.empty())return {};
  struct Scored { MemoryEpisode ep; double score; };
  std::vector<Scored> ranked;
  for(const auto& ep:episodes_){
   if(ep.legacy_generated_reply())continue;
   std::string corpus=ep.goal+" "+ep.strategy+" "+ep.lesson;
   for(const auto& t:ep.tags){corpus.push_back(' ');corpus+=t;}
   const auto terms=intelligence_detail::tokenize_terms(corpus);
   if(terms.empty())continue;
   std::size_t hits=0;
   for(const auto& qt:qterms)if(std::find(terms.begin(),terms.end(),qt)!=terms.end())++hits;
   if(hits==0)continue;
   const double overlap=static_cast<double>(hits)/static_cast<double>(qterms.size());
   const double w=studio_transfer_weight(ep.studio,target_studio);
   ranked.push_back({ep,overlap*w+(ep.outcome==EpisodeOutcome::Succeeded?0.10:0.05)});
  }
  std::sort(ranked.begin(),ranked.end(),[](const Scored& a,const Scored& b){
   if(a.score!=b.score)return a.score>b.score;
   if(a.ep.tick!=b.ep.tick)return a.ep.tick>b.ep.tick;
   return a.ep.id<b.ep.id;
  });
  std::vector<MemoryEpisode> out;
  const std::size_t limit=std::min(max_results,ranked.size());
  out.reserve(limit);
  for(std::size_t i=0;i<limit;++i)out.push_back(std::move(ranked[i].ep));
  return out;
 }
 bool save_to_file(const std::filesystem::path& path)const {
  if(episodes_.size()>kMaxEpisodes)return false;
  std::ostringstream body;
  body<<episodes_.size()<<'\n';
  for(const auto& ep:episodes_){
   if(!valid_episode(ep))return false;
   body<<std::quoted(ep.id)<<' '<<static_cast<unsigned>(ep.studio)<<' '
       <<std::quoted(ep.goal)<<' '<<std::quoted(ep.strategy)<<' '
       <<static_cast<unsigned>(ep.outcome)<<' '<<std::quoted(ep.lesson)<<' '
       <<std::setprecision(17)<<ep.quality_score<<' '<<ep.tick<<' '
       <<std::quoted(ep.superseded_by)<<' '<<ep.tags.size()<<'\n';
   for(const auto& tag:ep.tags)body<<std::quoted(tag)<<' ';
   body<<'\n';
  }
  return intelligence_detail::save_checksummed_file(path,"MTBAIMEM 1",body.str());
 }
 bool load_from_file(const std::filesystem::path& path,std::uintmax_t max_bytes=16ull*1024ull*1024ull) {
  std::string payload;
  if(!intelligence_detail::read_checksummed_file(path,"MTBAIMEM",1,payload,max_bytes))return false;
  std::istringstream body(payload);
  std::size_t count=0;
  if(!(body>>count)||count>kMaxEpisodes)return false;
  std::vector<MemoryEpisode> next;
  next.reserve(count);
  std::unordered_set<std::string> seen;
  for(std::size_t i=0;i<count;++i){
   MemoryEpisode ep;
   unsigned studio=0,outcome=0;
   std::size_t tag_count=0;
   if(!(body>>std::quoted(ep.id)>>studio>>std::quoted(ep.goal)>>std::quoted(ep.strategy)
             >>outcome>>std::quoted(ep.lesson)>>ep.quality_score>>ep.tick
             >>std::quoted(ep.superseded_by)>>tag_count)||
      studio>static_cast<unsigned>(StudioDomain::Simulation)||
      outcome>static_cast<unsigned>(EpisodeOutcome::Failed)||tag_count>32)return false;
   ep.studio=static_cast<StudioDomain>(studio);
   ep.outcome=static_cast<EpisodeOutcome>(outcome);
   ep.tags.resize(tag_count);
   for(std::size_t t=0;t<tag_count;++t){
    if(!(body>>std::quoted(ep.tags[t])))return false;
   }
   if(!valid_episode(ep)||!seen.insert(ep.id).second)return false;
   next.push_back(std::move(ep));
  }
  body>>std::ws;
  if(!body.eof())return false;
  episodes_=std::move(next);
  return true;
 }
 bool load_from_file_with_backup(const std::filesystem::path& path,
                                 std::uintmax_t max_bytes=16ull*1024ull*1024ull) {
  if(load_from_file(path,max_bytes))return true;
  auto bak=path;bak+=".bak";
  return load_from_file(bak,max_bytes);
 }
};

struct ReasoningQuery {
 std::string prompt;
 StudioDomain target_studio=StudioDomain::Shared;
 bool require_verified_only=false;
 std::size_t max_knowledge_hits=5;
 std::size_t max_memory_hits=5;
};

struct CrossStudioTransfer {
 StudioDomain from_studio=StudioDomain::Shared;
 std::string entry_id;
 std::string insight;
 double affinity=0.0;
};

struct ReasoningResult {
 bool ok=false;
 StudioDomain target_studio=StudioDomain::Shared;
 std::string primary_recommendation;
 std::string primary_entry_id;
 double confidence=0.0;
 std::vector<LocalKnowledgeMatch> retrieved_knowledge;
 std::vector<MemoryEpisode> recalled_episodes;
 std::vector<CrossStudioTransfer> cross_studio_transfers;
 std::vector<std::string> warnings;
 std::vector<std::string> action_steps;
 std::vector<std::string> reasoning_trace;
 std::string formatted_summary()const {
  if(!ok)return "No local knowledge or episodic memory matches this request yet.";
  std::ostringstream out;
  out<<"[MTB AI "<<studio_domain_name(target_studio)<<"] Recommendation: "<<primary_recommendation;
  if(!action_steps.empty()){
   out<<" | Steps: ";
   for(std::size_t i=0;i<action_steps.size();++i){
    if(i>0)out<<" -> ";
    out<<action_steps[i];
   }
  }
  if(!warnings.empty()){
   out<<" | Warnings: "<<warnings.front();
  }
  return out.str();
 }
};

// Combines Knowledge Retrieval + Episodic Outcome Memory + Cross-Studio
// Transfer Reasoning so MTB AI uses learned successes and avoids past failures.
class IntelligenceCore {
 LocalKnowledgeBase knowledge_;
 EpisodicMemoryStore memory_;
public:
 IntelligenceCore(){knowledge_.seed_defaults();}

 LocalKnowledgeBase& knowledge(){return knowledge_;}
 const LocalKnowledgeBase& knowledge()const{return knowledge_;}
 EpisodicMemoryStore& memory(){return memory_;}
 const EpisodicMemoryStore& memory()const{return memory_;}

 ReasoningResult reason(const ReasoningQuery& query)const {
  ReasoningResult result;
  result.target_studio=query.target_studio;
  if(query.prompt.empty()||query.prompt.size()>16384)return result;

  const auto primary_hits=knowledge_.search_for_studio(
   query.prompt,query.target_studio,false,query.max_knowledge_hits,query.require_verified_only);
  const auto episodes=memory_.recall(query.prompt,query.target_studio,query.max_memory_hits);
  result.retrieved_knowledge=primary_hits;
  if(!query.require_verified_only)result.recalled_episodes=episodes;

  // 1-hop expansion: use tags from top hit to discover cross-studio dependencies.
  if(!primary_hits.empty()&&result.retrieved_knowledge.size()<query.max_knowledge_hits){
   std::string tag_query;
   for(const auto& tag:primary_hits.front().entry.tags){
    if(!tag_query.empty())tag_query.push_back(' ');
    tag_query+=tag;
   }
   const auto expanded=knowledge_.search_for_studio(
    tag_query,query.target_studio,false,query.max_knowledge_hits,query.require_verified_only);
   for(const auto& cand:expanded){
    const bool already_present=std::any_of(
     result.retrieved_knowledge.begin(),result.retrieved_knowledge.end(),
     [&](const LocalKnowledgeMatch& m){return m.entry.id==cand.entry.id;});
    if(!already_present&&result.retrieved_knowledge.size()<query.max_knowledge_hits){
     result.retrieved_knowledge.push_back(cand);
    }
   }
  }

  // Evaluate candidate strategies against episodic memory (avoid known pitfalls).
  struct Candidate {
   std::string id;
   std::string label;
   std::string detail;
   double combined_score=0.0;
   bool verified=false;
   StudioDomain source_studio=StudioDomain::Shared;
  };
  std::vector<Candidate> candidates;

  // A known pitfall may supply a warning, never a recommendation or a
  // reference for a provider that would otherwise miss the warning.
  auto& hits=result.retrieved_knowledge;
  hits.erase(std::remove_if(hits.begin(),hits.end(),[&](const LocalKnowledgeMatch& hit){
   const auto track=memory_.track_record(hit.entry.id,query.target_studio);
   if(track.known_pitfall){
    std::string warn="Avoid '"+hit.entry.title+"'";
    if(!track.failure_lessons.empty())warn+=": "+track.failure_lessons.front();
    if(!track.superseded_by.empty())warn+=" (superseded by "+track.superseded_by+")";
    result.warnings.push_back(std::move(warn));
    return true;
   }
   const double mem_factor=0.70+0.30*track.empirical_score();
   candidates.push_back({hit.entry.id,hit.entry.title,hit.entry.summary,
      hit.score*mem_factor,hit.entry.verified,studio_from_domain_string(hit.entry.domain)});
   return false;
  }),hits.end());

  for(const auto& ep:episodes){
   const auto track=memory_.track_record(ep.strategy,query.target_studio);
   if(ep.outcome==EpisodeOutcome::Failed){
    std::string warn="Past failure in "+std::string(studio_domain_name(ep.studio))+
                     " using '"+ep.strategy+"': "+ep.lesson;
    if(!ep.superseded_by.empty())warn+=" (use "+ep.superseded_by+" instead)";
    if(std::find(result.warnings.begin(),result.warnings.end(),warn)==result.warnings.end()){
     result.warnings.push_back(std::move(warn));
    }
    continue;
   }
   // Raw episodes have no independent verification flag. Only promoted
   // knowledge may satisfy a verified-only query.
   if(query.require_verified_only||track.known_pitfall||ep.outcome!=EpisodeOutcome::Succeeded)continue;
   const bool already_in_knowledge=std::any_of(
    candidates.begin(),candidates.end(),
    [&](const Candidate& c){return c.id==ep.strategy;});
   if(!already_in_knowledge){
    const double affinity=studio_transfer_weight(ep.studio,query.target_studio);
    candidates.push_back({
     ep.strategy,
     ep.strategy,
     ep.lesson,
     (0.50+0.50*track.empirical_score())*affinity,
     false,
     ep.studio
    });
   }
  }

  if(candidates.empty())return result;

  std::sort(candidates.begin(),candidates.end(),[](const Candidate& a,const Candidate& b){
   if(a.combined_score!=b.combined_score)return a.combined_score>b.combined_score;
   return a.id<b.id;
  });

  const auto& best=candidates.front();
  result.ok=true;
  result.primary_entry_id=best.id;
  result.primary_recommendation=(best.verified?"":"Unverified candidate: ")+best.label+": "+best.detail;
  if(best.verified)result.confidence=std::max(0.1,std::min(1.0,best.combined_score));

  for(const auto& cand:candidates){
   if(cand.source_studio!=query.target_studio&&cand.source_studio!=StudioDomain::Shared){
    result.cross_studio_transfers.push_back({
     cand.source_studio,
     cand.id,
     cand.label+" — "+cand.detail,
     studio_transfer_weight(cand.source_studio,query.target_studio)
    });
   }
  }

  result.action_steps.push_back((best.verified?"Apply ":"Evaluate before use: ")+best.label);
  for(const auto& transfer:result.cross_studio_transfers){
   result.action_steps.push_back(
    "Align cross-studio requirement from "+std::string(studio_domain_name(transfer.from_studio))+
    " ("+transfer.entry_id+")");
   if(result.action_steps.size()>=4)break;
  }
  if(!result.warnings.empty()){
   result.action_steps.push_back("Verify pitfall guard: "+result.warnings.front());
  }
  result.action_steps.push_back("Record outcome into episodic memory for future "+
                                std::string(studio_domain_name(query.target_studio))+" tasks");

  result.reasoning_trace.push_back("Retrieved "+std::to_string(result.retrieved_knowledge.size())+
                                   " knowledge entries for studio="+studio_domain_name(query.target_studio));
  result.reasoning_trace.push_back("Recalled "+std::to_string(episodes.size())+" episodic memory records");
  result.reasoning_trace.push_back("Selected '"+best.id+"' (score="+std::to_string(best.combined_score)+")");
  if(!result.cross_studio_transfers.empty()){
   result.reasoning_trace.push_back("Transferred "+std::to_string(result.cross_studio_transfers.size())+
                                    " cross-studio insights");
  }
  if(!result.warnings.empty()){
   result.reasoning_trace.push_back("Attached "+std::to_string(result.warnings.size())+
                                    " failure-avoidance warnings");
  }
  return result;
 }

 bool learn_from_outcome(const MemoryEpisode& ep,bool promote_verified_knowledge=true) {
  if(!memory_.record(ep))return false;
  if(promote_verified_knowledge&&!ep.legacy_generated_reply()&&
     ep.outcome==EpisodeOutcome::Succeeded&&ep.quality_score>=0.7){
   const auto track=memory_.track_record(ep.strategy,ep.studio);
   if(track.successes>=2&&!track.known_pitfall&&!knowledge_.find(ep.strategy)){
    knowledge_.upsert({
     ep.strategy,
     studio_domain_name(ep.studio),
     intelligence_detail::utf8_prefix(ep.goal,256),
     ep.lesson,
     ep.tags,
     "learned:episodic-memory",
     true,
     static_cast<std::uint32_t>(track.successes)
    });
   }
  }
  return true;
 }
};

} // namespace mtb::ai
