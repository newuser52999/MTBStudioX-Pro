#pragma once
#include "sim_make_engine_registry.hpp"
#include <algorithm>
#include <cstdint>
#include <string>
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
class AssetCatalog {
 std::vector<AssetRecord> records_;
 static bool safe_relative_path(const std::string& path) {
  if(path.empty()||path.size()>512||path.front()=='/'||path.front()=='\\'||
     path.find(':')!=std::string::npos||path.find('\0')!=std::string::npos)return false;
  std::string segment;
  for(char c:path) {
   if(c=='/'||c=='\\') { if(segment==".."||segment.empty())return false;segment.clear(); }
   else segment.push_back(c);
  }
  return segment!=".."&&!segment.empty();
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
 std::size_t count(EngineId engine)const {
  return static_cast<std::size_t>(std::count_if(records_.begin(),records_.end(),[engine](const auto& item){return item.engine==engine;}));
 }
 bool add(const AssetRecord& item) {
  if(!valid(item)||find(item.id)||records_.size()>=100000)return false;
  records_.push_back(item);return true;
 }
 bool set_import_result(std::uint64_t id,AssetState state,const std::string& content_hash) {
  if(static_cast<unsigned>(state)>static_cast<unsigned>(AssetState::Failed)||content_hash.size()>128)return false;
  for(auto& item:records_)if(item.id==id){item.state=state;if(!content_hash.empty())item.content_hash=content_hash;return true;}
  return false;
 }
 bool remove(std::uint64_t id) {
  auto i=std::find_if(records_.begin(),records_.end(),[id](const auto& item){return item.id==id;});
  if(i==records_.end())return false;records_.erase(i);return true;
 }
};
} // namespace mtb::sim_make
