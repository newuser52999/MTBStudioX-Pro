#pragma once
#include "media_timeline_playback.hpp"
#include <cstdint>
#include <unordered_map>

namespace mtb::sim_make {
struct MediaSubtitleCue {
 std::uint64_t clip_id=0,track_id=0,start_ms=0,end_ms=0;
 const std::string* text=nullptr;
};
class MediaSubtitleSink {
public:
 virtual ~MediaSubtitleSink()=default;
 virtual bool show(const MediaSubtitleCue& cue)=0;
 virtual void hide(std::uint64_t clip_id)noexcept=0;
};
// Sends active subtitle cues from the shared Movie Studio playhead to a
// renderer. Text storage remains owned by the timeline, not copied per frame.
class MediaTimelineSubtitleSync {
 std::unordered_map<std::uint64_t,std::uint64_t> active_;
 std::uint64_t last_seek_revision_=0;
public:
 bool update(const MediaTimelinePlayback& playback,MediaSubtitleSink& sink){
  std::unordered_map<std::uint64_t,std::uint64_t> desired;
  if(playback.playing()){
   for(const auto* clip:playback.active_clips())
    if(clip&&clip->kind==MediaClipKind::Subtitle)desired.emplace(clip->id,clip->track_id);
  }
  for(const auto& item:active_)
   if(desired.find(item.first)==desired.end())sink.hide(item.first);
  bool ok=true;
  const auto* timeline=playback.timeline();
  std::unordered_map<std::uint64_t,std::uint64_t> next_active;
  for(const auto& item:desired){
   const auto found=active_.find(item.first);
   if(found!=active_.end()&&playback.seek_revision()==last_seek_revision_){
    next_active.emplace(item);continue;
   }
   const auto* clip=timeline?timeline->find(item.first):nullptr;
   if(!clip){ok=false;continue;}
   MediaSubtitleCue cue{clip->id,clip->track_id,clip->start_ms,clip->end_ms(),&clip->text};
   if(sink.show(cue))next_active.emplace(item);
   else{
    ok=false;
    if(found!=active_.end())next_active.emplace(*found);
   }
  }
  active_=std::move(next_active);
  if(ok)last_seek_revision_=playback.seek_revision();
  return ok;
 }
 void hide_all(MediaSubtitleSink& sink)noexcept{
  for(const auto& item:active_)sink.hide(item.first);
  active_.clear();last_seek_revision_=0;
 }
 std::size_t active_count()const{return active_.size();}
};
} // namespace mtb::sim_make
