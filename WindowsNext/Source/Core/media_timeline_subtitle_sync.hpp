#pragma once
#include "media_timeline_playback.hpp"
#include <cstdint>
#include <string>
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
// renderer. Snapshot the last displayed text only when a cue changes.
class MediaTimelineSubtitleSync {
 struct DisplayedCue {
  std::uint64_t track,start,end;
  std::string text;
 };
 std::unordered_map<std::uint64_t,DisplayedCue> active_;
 std::uint64_t last_seek_revision_=0;
public:
 bool update(const MediaTimelinePlayback& playback,MediaSubtitleSink& sink){
  std::unordered_map<std::uint64_t,const MediaTimelineClip*> desired;
  if(playback.previewing()){
   for(const auto* clip:playback.active_clips())
    if(clip&&clip->kind==MediaClipKind::Subtitle)desired.emplace(clip->id,clip);
  }
  for(auto it=active_.begin();it!=active_.end();){
   if(desired.count(it->first)){++it;continue;}
   sink.hide(it->first);
   it=active_.erase(it);
  }
  bool ok=true;
  for(const auto& item:desired){
   const auto& clip=*item.second;
   const auto found=active_.find(clip.id);
   if(found!=active_.end()&&playback.seek_revision()==last_seek_revision_){
    const auto& old=found->second;
    if(old.track==clip.track_id&&old.start==clip.start_ms&&
       old.end==clip.end_ms()&&old.text==clip.text)continue;
   }
   if(sink.show({clip.id,clip.track_id,clip.start_ms,clip.end_ms(),&clip.text})){
    active_.insert_or_assign(clip.id,DisplayedCue{clip.track_id,clip.start_ms,clip.end_ms(),clip.text});
   }else{
    if(found!=active_.end()){sink.hide(clip.id);active_.erase(found);}
    ok=false;
   }
  }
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
