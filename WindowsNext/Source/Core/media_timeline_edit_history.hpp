#pragma once
#include "media_timeline.hpp"
#include <cstddef>
#include <functional>
#include <vector>
namespace mtb::sim_make {
class MediaTimelineEditHistory final {
 std::vector<std::vector<MediaTimelineClip>> undo_,redo_;
 std::size_t limit_=100U;
 static bool same_clip(const MediaTimelineClip& a,const MediaTimelineClip& b){
  return a.id==b.id&&a.track_id==b.track_id&&a.asset_id==b.asset_id&&a.kind==b.kind&&
   a.start_ms==b.start_ms&&a.source_in_ms==b.source_in_ms&&a.duration_ms==b.duration_ms&&a.text==b.text;
 }
 static bool same(const std::vector<MediaTimelineClip>& a,const std::vector<MediaTimelineClip>& b){
  if(a.size()!=b.size())return false;
  for(std::size_t i=0;i<a.size();++i)if(!same_clip(a[i],b[i]))return false;
  return true;
 }
 void push_undo(std::vector<MediaTimelineClip> state){
  if(limit_==0U)return;
  undo_.push_back(std::move(state));
  if(undo_.size()>limit_)undo_.erase(undo_.begin());
 }
public:
 bool record(const std::vector<MediaTimelineClip>& before,const std::vector<MediaTimelineClip>& after){
  if(same(before,after))return false;
  push_undo(before);redo_.clear();return true;
 }
 explicit MediaTimelineEditHistory(std::size_t limit=100U):limit_(limit){}
 bool execute(MediaTimeline& timeline,const AssetCatalog& assets,const std::function<bool()>& edit){
  if(!edit)return false;
  const auto before=timeline.clips();
  if(!edit()){
   if(!same(before,timeline.clips()))timeline.replace_all(before,assets);
   return false;
  }
  if(same(before,timeline.clips()))return true;
  push_undo(before);redo_.clear();return true;
 }
 bool undo(MediaTimeline& timeline,const AssetCatalog& assets){
  if(undo_.empty())return false;
  auto target=undo_.back();const auto current=timeline.clips();
  if(!timeline.replace_all(target,assets))return false;
  undo_.pop_back();redo_.push_back(current);return true;
 }
 bool redo(MediaTimeline& timeline,const AssetCatalog& assets){
  if(redo_.empty())return false;
  auto target=redo_.back();const auto current=timeline.clips();
  if(!timeline.replace_all(target,assets))return false;
  redo_.pop_back();push_undo(current);return true;
 }
 void clear()noexcept{undo_.clear();redo_.clear();}
 std::size_t undo_count()const noexcept{return undo_.size();}
 std::size_t redo_count()const noexcept{return redo_.size();}
};
} // namespace mtb::sim_make
