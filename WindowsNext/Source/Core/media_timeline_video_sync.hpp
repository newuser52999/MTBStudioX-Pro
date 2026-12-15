#pragma once
#include "media_timeline_playback.hpp"
#include <cstdint>
#include <limits>
#include <map>
#include <unordered_map>

namespace mtb::sim_make {
struct MediaVideoCommand {
 std::uint64_t clip_id=0,asset_id=0,source_position_ms=0;
};
class MediaVideoSink {
public:
 virtual ~MediaVideoSink()=default;
 virtual bool supports_paused_preview()const{return false;}
 virtual bool open(const MediaVideoCommand& command)=0;
 virtual bool seek(std::uint64_t clip_id,std::uint64_t source_position_ms)=0;
 // Returning false invalidates this clip until it is closed and reopened.
 virtual bool present(std::uint64_t clip_id,std::uint64_t source_position_ms)=0;
 virtual void close(std::uint64_t clip_id)noexcept=0;
};
// Drives video decoder/render sinks from the same project playhead used by
// audio and subtitles. Decoder implementation remains a pluggable backend.
class MediaTimelineVideoSync {
 std::unordered_map<std::uint64_t,MediaVideoCommand> active_;
 std::uint64_t last_timeline_position_ms_=0;
 std::uint64_t last_seek_revision_=0;
 static bool add_checked(std::uint64_t a,std::uint64_t b,std::uint64_t& out){
  if(b>(std::numeric_limits<std::uint64_t>::max)()-a)return false;
  out=a+b;return true;
 }
public:
 bool update(const MediaTimelinePlayback& playback,MediaVideoSink& sink){
  // Present the lowest clip ID first. If it fails, closing it frees the
  // viewport before the next overlapping clip presents its frame.
  std::map<std::uint64_t,MediaVideoCommand> desired;
  const auto timeline_position=playback.position_ms();
  const bool discontinuity=playback.seek_revision()!=last_seek_revision_;
  bool ok=true;
  if((playback.playing()||(playback.previewing()&&sink.supports_paused_preview()))){
   for(const auto* clip:playback.active_clips()){
    if(!clip||clip->kind!=MediaClipKind::Video||!clip->asset_id)continue;
    std::uint64_t source_position=0U;
    if(!add_checked(clip->source_in_ms,timeline_position-clip->start_ms,source_position)){ok=false;continue;}
    desired.emplace(clip->id,MediaVideoCommand{clip->id,clip->asset_id,source_position});
   }
  }
  for(const auto& item:active_)if(desired.find(item.first)==desired.end())sink.close(item.first);
  std::unordered_map<std::uint64_t,MediaVideoCommand> next_active;
  for(const auto& item:desired){
   const auto found=active_.find(item.first);
   if(found==active_.end()||found->second.asset_id!=item.second.asset_id){
    if(found!=active_.end())sink.close(item.first);
    if(!sink.open(item.second)){ok=false;continue;}
   }else{
    const auto elapsed=timeline_position>=last_timeline_position_ms_?timeline_position-last_timeline_position_ms_:0;
    std::uint64_t expected=0U;
    const bool expected_valid=add_checked(found->second.source_position_ms,elapsed,expected);
    if((discontinuity||!expected_valid||expected!=item.second.source_position_ms)&&!sink.seek(item.first,item.second.source_position_ms)){
     // Release the old decoder before retrying open on the next update.
     sink.close(item.first);ok=false;continue;
    }
   }
   if(!sink.present(item.first,item.second.source_position_ms)){
    sink.close(item.first);
    ok=false;
    continue;
   }
   next_active.emplace(item.first,item.second);
  }
  active_=std::move(next_active);
  last_timeline_position_ms_=timeline_position;
  last_seek_revision_=playback.seek_revision();
  return ok;
 }
 void close_all(MediaVideoSink& sink)noexcept{
  for(const auto& item:active_)sink.close(item.first);
  active_.clear();last_timeline_position_ms_=0;last_seek_revision_=0;
 }
 std::size_t active_count()const{return active_.size();}
};
} // namespace mtb::sim_make
