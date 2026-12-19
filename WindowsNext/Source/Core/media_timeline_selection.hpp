#pragma once
#include "media_timeline.hpp"
#include <algorithm>
#include <cstdint>
#include <limits>
#include <vector>
namespace mtb::sim_make {
class MediaTimelineSelection final {
 std::vector<std::uint64_t> ids_;
 bool has(std::uint64_t id) const { return std::binary_search(ids_.begin(),ids_.end(),id); }
public:
 bool select(std::uint64_t id,const MediaTimeline& timeline,bool additive=false) {
  if(!id||!timeline.find(id)) return false;
  if(!additive) ids_.clear();
  auto it=std::lower_bound(ids_.begin(),ids_.end(),id);
  if(it==ids_.end()||*it!=id) ids_.insert(it,id);
  return true;
 }
 bool toggle(std::uint64_t id,const MediaTimeline& timeline) {
  if(!id||!timeline.find(id)) return false;
  auto it=std::lower_bound(ids_.begin(),ids_.end(),id);
  if(it!=ids_.end()&&*it==id) ids_.erase(it); else ids_.insert(it,id);
  return true;
 }
 void clear() noexcept { ids_.clear(); }
 bool selected(std::uint64_t id) const { return has(id); }
 const std::vector<std::uint64_t>& ids() const noexcept { return ids_; }
 std::size_t size() const noexcept { return ids_.size(); }
 bool trim_end_by(MediaTimeline& timeline,const AssetCatalog& assets,std::int64_t delta) const {
  if(ids_.empty()||delta==0) return false;
  auto candidate=timeline.clips();
  for(auto& c:candidate) if(has(c.id)) {
   if(delta<0) { auto n=static_cast<std::uint64_t>(-(delta+1))+1U; if(n>=c.duration_ms)return false; c.duration_ms-=n; }
   else { auto n=static_cast<std::uint64_t>(delta); if(n>(std::numeric_limits<std::uint64_t>::max)()-c.duration_ms)return false; c.duration_ms+=n; }
  }
  for(auto id:ids_) if(!timeline.find(id)) return false;
  return timeline.replace_all(candidate,assets);
 }
 bool move_by(MediaTimeline& timeline,const AssetCatalog& assets,std::int64_t delta) const {
  if(ids_.empty()||delta==0) return false;
  auto candidate=timeline.clips();
  for(auto& c:candidate) if(has(c.id)) {
   if(delta<0) { auto n=static_cast<std::uint64_t>(-(delta+1))+1U; if(n>c.start_ms)return false; c.start_ms-=n; }
   else { auto n=static_cast<std::uint64_t>(delta); if(n>(std::numeric_limits<std::uint64_t>::max)()-c.start_ms)return false; c.start_ms+=n; }
  }
  for(auto id:ids_) if(!timeline.find(id)) return false;
  return timeline.replace_all(candidate,assets);
 }
};
}