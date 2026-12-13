#pragma once
#include "media_timeline_playback.hpp"
#include <cstdint>
#include <unordered_map>

namespace mtb::sim_make {
struct MediaImageCommand {
 std::uint64_t clip_id=0,asset_id=0,track_id=0;
};
class MediaImageSink {
public:
 virtual ~MediaImageSink()=default;
 virtual bool show(const MediaImageCommand& command)=0;
 virtual void hide(std::uint64_t clip_id)noexcept=0;
};
// Presents still-image clips while the shared timeline is playing. The
// renderer owns texture loading/caching; this layer handles clip lifetime.
class MediaTimelineImageSync {
 std::unordered_map<std::uint64_t,MediaImageCommand> active_;
public:
 bool update(const MediaTimelinePlayback& playback,MediaImageSink& sink){
  std::unordered_map<std::uint64_t,MediaImageCommand> desired;
  if(playback.playing()&&playback.timeline()){
   for(const auto* clip:playback.active_clips())
    if(clip&&clip->kind==MediaClipKind::Image&&clip->asset_id)desired.emplace(clip->id,MediaImageCommand{clip->id,clip->asset_id,clip->track_id});
  }
  for(const auto& item:active_)
   if(desired.find(item.first)==desired.end())sink.hide(item.first);
  bool ok=true;
  std::unordered_map<std::uint64_t,MediaImageCommand> next;
  for(const auto& item:desired){
   const auto found=active_.find(item.first);
   if(found!=active_.end()&&found->second.asset_id==item.second.asset_id&&
      found->second.track_id==item.second.track_id){next.emplace(item);continue;}
   if(sink.show(item.second))next.emplace(item);
   else{
    if(found!=active_.end())sink.hide(item.first);
    ok=false;
   }
  }
  active_=std::move(next);
  return ok;
 }
 void hide_all(MediaImageSink& sink)noexcept{
  for(const auto& item:active_)sink.hide(item.first);
  active_.clear();
 }
 std::size_t active_count()const{return active_.size();}
};
} // namespace mtb::sim_make
