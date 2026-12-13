#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace mtb::sim_make {
enum class AiProvider { None, Local, Remote };
struct ResearchSource { std::string uri,version,title; };
class AiPolicy {
 AiProvider provider_=AiProvider::None;
 bool enabled_=false,research_enabled_=false,online_enabled_=false;
 std::vector<ResearchSource> sources_;
public:
 AiProvider provider()const{return provider_;}
 bool enabled()const{return enabled_;}
 bool research_enabled()const{return research_enabled_;}
 bool online_enabled()const{return online_enabled_;}
 const std::vector<ResearchSource>& sources()const{return sources_;}
 bool configure(AiProvider provider,bool enabled,bool online) {
  if(static_cast<unsigned>(provider)>static_cast<unsigned>(AiProvider::Remote)||
     (enabled&&provider==AiProvider::None)||(provider==AiProvider::Remote&&enabled&&!online))return false;
  provider_=provider;enabled_=enabled;online_enabled_=online;
  if(!enabled_||provider_==AiProvider::None){research_enabled_=false;sources_.clear();}
  return true;
 }
 bool set_research_enabled(bool enabled) {
  if(enabled&&!enabled_)return false;
  research_enabled_=enabled;if(!enabled)sources_.clear();return true;
 }
 bool record_source(const ResearchSource& source) {
  if(!enabled_||!research_enabled_||source.uri.empty()||source.uri.size()>2048||
     source.version.empty()||source.version.size()>128||source.title.size()>256)return false;
  if(std::any_of(sources_.begin(),sources_.end(),[&](const auto& item){return item.uri==source.uri&&item.version==source.version;}))return false;
  if(sources_.size()>=10000)return false;
  sources_.push_back(source);return true;
 }
};
} // namespace mtb::sim_make
