#pragma once
#include "sim_make_engine_registry.hpp"
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace mtb::sim_make {
enum class AssetKind : std::uint8_t { Character, Stage, Background, Animation, Audio, Effect, TileSet, Building, Road, Vehicle, UserInterface };
enum class AssetState : std::uint8_t { Pending, Imported, Failed };
struct AssetRecord {
 std::uint64_t id=0;
 EngineId engine=EngineId::Platformer;
 AssetKind kind=AssetKind::Character;
 std::string logical_name;
 std::string relative_source;
 std::string content_hash;
 AssetState state=AssetState::Pending;
};
struct AudioAssetBinding {
 std::uint8_t engine=0;
 std::uint8_t event=0;
 std::uint64_t asset_id=0;
 float gain=1.0f;
};
class AssetCatalog {
 std::vector<AssetRecord> records_;
 static bool safe_relative_path(const std::string& path) {
  if(path.empty()||path.size()>512||path.front()=='/'||path.front()=='\\'||
     path.find(':')!=std::string::npos||path.find('\0')!=std::string::npos)return false;
  std::string segment;
  for(char c:path) {
   if(c=='/'||c=='\\') { if(segment==".."||segment=="."||segment.empty())return false;segment.clear(); }
   else { if(static_cast<unsigned char>(c)<32||c=='<'||c=='>'||c=='\"'||c=='|'||c=='?'||c=='*')return false;segment.push_back(c); }
  }
  return segment!=".."&&segment!="."&&!segment.empty();
 }
 static bool valid(const AssetRecord& item) {
  return item.id&&static_cast<unsigned>(item.engine)<engines.size()&&
   static_cast<unsigned>(item.kind)<=static_cast<unsigned>(AssetKind::UserInterface)&&
   static_cast<unsigned>(item.state)<=static_cast<unsigned>(AssetState::Failed)&&
   !item.logical_name.empty()&&item.logical_name.size()<=128&&
   safe_relative_path(item.relative_source)&&item.content_hash.size()<=128;
 }
public:
 const std::vector<AssetRecord>& records()const{return records_;}
 const AssetRecord* find(std::uint64_t id)const {
  for(const auto& item:records_)if(item.id==id)return &item;
  return nullptr;
 }
 const AssetRecord* find_by_name(EngineId engine,const std::string& name)const {
  for(const auto& item:records_)if(item.engine==engine&&item.logical_name==name)return &item;
  return nullptr;
 }
 std::vector<const AssetRecord*> filter(EngineId engine,AssetKind kind,AssetState state)const {
  std::vector<const AssetRecord*> result;
  for(const auto& item:records_)if(item.engine==engine&&item.kind==kind&&item.state==state)result.push_back(&item);
  return result;
 }
 std::size_t count(EngineId engine)const {
  return static_cast<std::size_t>(std::count_if(records_.begin(),records_.end(),[engine](const auto& item){return item.engine==engine;}));
 }
 bool add(const AssetRecord& item) {
  if(!valid(item)||find(item.id)||records_.size()>=100000)return false;
  // Restore legacy persisted records without reviving an invalid digest.
  AssetRecord candidate=item;
  if(candidate.state==AssetState::Failed)candidate.content_hash.clear();
  records_.push_back(std::move(candidate));
  return true;
 }
 bool set_import_result(std::uint64_t id,AssetState state,const std::string& content_hash) {
  if(static_cast<unsigned>(state)>static_cast<unsigned>(AssetState::Failed)||
     content_hash.size()>128)return false;
  // A failed decode invalidates any previously stored digest. Do not leave a
  // stale successful-import hash attached to an asset now marked Failed.
  for(auto& item:records_)if(item.id==id){
   item.state=state;
   if(state==AssetState::Failed)item.content_hash.clear();
   else if(!content_hash.empty())item.content_hash=content_hash;
   return true;
  }
  return false;
 }
 bool remove(std::uint64_t id) {
  auto i=std::find_if(records_.begin(),records_.end(),[id](const auto& item){return item.id==id;});
  if(i==records_.end())return false;
  records_.erase(i);
  return true;
 }
 bool rename(std::uint64_t id,const std::string& logical_name,const std::string& relative_source){
  auto i=std::find_if(records_.begin(),records_.end(),[id](const auto& item){return item.id==id;});
  if(i==records_.end())return false;
  AssetRecord candidate=*i;candidate.logical_name=logical_name;candidate.relative_source=relative_source;
  if(!valid(candidate))return false;
  for(const auto& other:records_)if(other.id!=id&&other.relative_source==relative_source)return false;
  *i=std::move(candidate);return true;
 }
};
class AudioBindingCatalog {
 std::vector<AudioAssetBinding> records_;
public:
 const std::vector<AudioAssetBinding>& records()const{return records_;}
 const AudioAssetBinding* find(std::uint8_t engine,std::uint8_t event)const{
  for(const auto& value:records_)if(value.engine==engine&&value.event==event)return &value;
  return nullptr;
 }
 bool bind(const AudioAssetBinding& value,const AssetCatalog& assets);
 bool remove(std::uint8_t engine,std::uint8_t event){
  auto i=std::find_if(records_.begin(),records_.end(),[&](const auto& v){return v.engine==engine&&v.event==event;});
  if(i==records_.end())return false;
  records_.erase(i);
  return true;
 }
};

inline bool AudioBindingCatalog::bind(const AudioAssetBinding& value,const AssetCatalog& assets){
 const auto* asset=assets.find(value.asset_id);
 const std::uint8_t expected_engine=value.event<=5?0:(value.event<=11?1:(value.event<=19?2:(value.event<=26?3:4)));
 if(value.engine>4||value.event>=29||value.engine!=expected_engine||!asset||asset->kind!=AssetKind::Audio||
    asset->state!=AssetState::Imported||
    (value.engine!=4&&static_cast<unsigned>(asset->engine)!=value.engine)||
    !std::isfinite(value.gain)||value.gain<0||value.gain>4)return false;
 auto existing=std::find_if(records_.begin(),records_.end(),[&](const auto& v){return v.engine==value.engine&&v.event==value.event;});
 if(existing!=records_.end()){*existing=value;return true;}
 if(records_.size()>=29)return false;
 records_.push_back(value);return true;
}
} // namespace mtb::sim_make
