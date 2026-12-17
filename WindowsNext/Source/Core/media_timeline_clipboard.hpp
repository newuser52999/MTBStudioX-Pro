#pragma once
#include "media_timeline_selection.hpp"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <vector>
namespace mtb::sim_make {
class MediaTimelineClipboard final {
 std::vector<MediaTimelineClip> clips_;
 std::uint64_t origin_ms_=0;
public:
 bool copy(const MediaTimeline& timeline,const MediaTimelineSelection& selection) {
  if(selection.size()==0U)return false;
  std::vector<MediaTimelineClip> copied;
  copied.reserve(selection.size());
  for(const auto id:selection.ids()){
   const auto* clip=timeline.find(id);
   if(!clip)return false;
   copied.push_back(*clip);
  }
  const auto first=std::min_element(copied.begin(),copied.end(),
   [](const auto& a,const auto& b){return a.start_ms<b.start_ms;});
  origin_ms_=first->start_ms;
  clips_=std::move(copied);
  return true;
 }
 bool paste(MediaTimeline& timeline,const AssetCatalog& assets,std::uint64_t playhead_ms,
            MediaTimelineSelection* new_selection=nullptr)const {
  if(clips_.empty())return false;
  auto candidate=timeline.clips();
  std::uint64_t next_id=1U;
  for(const auto& clip:candidate){
   if(clip.id==(std::numeric_limits<std::uint64_t>::max)())return false;
   next_id=(std::max)(next_id,clip.id+1U);
  }
  std::vector<std::uint64_t> pasted_ids;
  pasted_ids.reserve(clips_.size());
  for(const auto& source:clips_){
   if(next_id==0U||(std::numeric_limits<std::uint64_t>::max)()==next_id)return false;
   auto clip=source;
   const auto offset=source.start_ms-origin_ms_;
   if(offset>(std::numeric_limits<std::uint64_t>::max)()-playhead_ms)return false;
   clip.start_ms=playhead_ms+offset;
   clip.id=next_id++;
   candidate.push_back(std::move(clip));
   pasted_ids.push_back(next_id-1U);
  }
  if(!timeline.replace_all(candidate,assets))return false;
  if(new_selection){
   new_selection->clear();
   for(const auto id:pasted_ids)if(!new_selection->select(id,timeline,true))return false;
  }
  return true;
 }
 void clear()noexcept{clips_.clear();origin_ms_=0U;}
 bool empty()const noexcept{return clips_.empty();}
 std::size_t size()const noexcept{return clips_.size();}
};
} // namespace mtb::sim_make
