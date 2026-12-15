#pragma once
#include "media_timeline_playback.hpp"
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <vector>

namespace mtb::sim_make {
struct MediaAudioCommand {
 std::uint64_t clip_id=0,asset_id=0,source_position_ms=0,source_end_ms=0;
};
class MediaAudioSink {
public:
 virtual ~MediaAudioSink()=default;
 virtual bool start(const MediaAudioCommand& command)=0;
 virtual bool seek(std::uint64_t clip_id,std::uint64_t source_position_ms)=0;
 virtual bool behind(std::uint64_t,std::uint64_t)const{return false;}
 virtual void stop(std::uint64_t clip_id)noexcept=0;
};
// Bridges the shared playhead to an audio backend. It schedules only audio
// clips and keeps source time aligned after seeks and timeline jumps.
class MediaTimelineAudioSync {
 std::unordered_map<std::uint64_t,MediaAudioCommand> active_;
 std::uint64_t last_timeline_position_ms_=0;
 std::uint64_t last_seek_revision_=0;
 static bool add_checked(std::uint64_t a,std::uint64_t b,std::uint64_t& out){
  if(b>(std::numeric_limits<std::uint64_t>::max)()-a)return false;
  out=a+b;return true;
 }
public:
 bool update(const MediaTimelinePlayback& playback,MediaAudioSink& sink){
  std::unordered_map<std::uint64_t,MediaAudioCommand> desired;
  const auto timeline_position=playback.position_ms();
  const bool discontinuity=playback.seek_revision()!=last_seek_revision_;
  bool ok=true;
  if(playback.playing()){
   for(const auto* clip:playback.active_clips()){
    if(!clip||clip->kind!=MediaClipKind::Audio||!clip->asset_id)continue;
    std::uint64_t source_position=0U,source_end=0U;
    if(!add_checked(clip->source_in_ms,timeline_position-clip->start_ms,source_position)||
       !add_checked(clip->source_in_ms,clip->duration_ms,source_end)){ok=false;continue;}
    desired.emplace(clip->id,MediaAudioCommand{clip->id,clip->asset_id,source_position,source_end});
   }
  }
  for(const auto& item:active_){
   if(desired.find(item.first)==desired.end())sink.stop(item.first);
  }
  std::unordered_map<std::uint64_t,MediaAudioCommand> next_active;
  for(const auto& item:desired){
   auto found=active_.find(item.first);
   if(found==active_.end()||found->second.asset_id!=item.second.asset_id||
      found->second.source_end_ms!=item.second.source_end_ms){
    if(found!=active_.end())sink.stop(item.first);
    if(!sink.start(item.second)){ok=false;continue;}
    next_active.emplace(item.first,item.second);
   }else{
    const auto elapsed=timeline_position>=last_timeline_position_ms_?timeline_position-last_timeline_position_ms_:0;
    std::uint64_t expected=0U;
    const bool expected_valid=add_checked(found->second.source_position_ms,elapsed,expected);
    if((discontinuity||!expected_valid||expected!=item.second.source_position_ms||
        sink.behind(item.first,item.second.source_position_ms))&&!sink.seek(item.first,item.second.source_position_ms)){
     // A failed seek may have destroyed the voice. Restart at the next playhead update.
     sink.stop(item.first);ok=false;
    }else next_active.emplace(item.first,item.second);
   }
  }
  active_=std::move(next_active);
  last_timeline_position_ms_=timeline_position;
  last_seek_revision_=playback.seek_revision();
  return ok;
 }
 void stop_all(MediaAudioSink& sink)noexcept{
  for(const auto& item:active_)sink.stop(item.first);
  active_.clear();last_timeline_position_ms_=0;last_seek_revision_=0;
 }
 std::size_t active_count()const{return active_.size();}
};
} // namespace mtb::sim_make
