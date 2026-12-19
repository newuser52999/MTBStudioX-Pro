#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace mtb::audio {
struct DialogueCue {
 std::uint64_t id=0;
 std::uint64_t start_ms=0;
 std::uint64_t end_ms=0;
 std::string text;
 std::string locale="en";
 std::uint64_t voice_asset_id=0;
};
class DialogueTrack {
 std::vector<DialogueCue> cues_;
 static bool valid(const DialogueCue& cue){
  return cue.id!=0&&cue.start_ms<cue.end_ms&&cue.end_ms<=24ull*60ull*60ull*1000ull&&
         !cue.text.empty()&&cue.text.size()<=4096&&!cue.locale.empty()&&cue.locale.size()<=32;
 }
public:
 bool add(DialogueCue cue){
  if(!valid(cue)||find(cue.id))return false;
  cues_.push_back(std::move(cue));
  std::stable_sort(cues_.begin(),cues_.end(),[](const auto& a,const auto& b){
   return a.start_ms<b.start_ms||(a.start_ms==b.start_ms&&a.id<b.id);
  });
  return true;
 }
 // Replace an existing cue without losing it when validation fails.
 bool update(DialogueCue cue){
  if(!valid(cue))return false;
  auto it=std::find_if(cues_.begin(),cues_.end(),[&cue](const auto& existing){return existing.id==cue.id;});
  if(it==cues_.end())return false;
  *it=std::move(cue);
  std::stable_sort(cues_.begin(),cues_.end(),[](const auto& a,const auto& b){
   return a.start_ms<b.start_ms||(a.start_ms==b.start_ms&&a.id<b.id);
  });
  return true;
 }
 bool remove(std::uint64_t id){
  auto it=std::find_if(cues_.begin(),cues_.end(),[id](const auto& cue){return cue.id==id;});
  if(it==cues_.end())return false;
  cues_.erase(it);return true;
 }
 const DialogueCue* find(std::uint64_t id)const{
  for(const auto& cue:cues_)if(cue.id==id)return &cue;
  return nullptr;
 }
 std::vector<const DialogueCue*> active_subtitles(std::uint64_t time_ms)const{
  std::vector<const DialogueCue*> active;
  for(const auto& cue:cues_)if(time_ms>=cue.start_ms&&time_ms<cue.end_ms)active.push_back(&cue);
  return active;
 }
 const std::vector<DialogueCue>& cues()const{return cues_;}
 std::size_t size()const{return cues_.size();}
 void clear(){cues_.clear();}
};
} // namespace mtb::audio
