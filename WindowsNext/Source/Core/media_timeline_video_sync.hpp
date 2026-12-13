#pragma once
#include "media_timeline_playback.hpp"
#include <cstdint>
#include <unordered_map>

namespace mtb::sim_make {
struct MediaVideoCommand {
 std::uint64_t clip_id=0,asset_id=0,source_position_ms=0;
};
class MediaVideoSink {
public:
 virtual ~MediaVideoSink()=default;
 virtual bool open(const MediaVideoCommand& command)=0;
 virtual bool seek(std::uint64_t clip_id,std::uint64_t source_position_ms)=0;
 virtual bool present(std::uint64_t clip_id,std::uint64_t source_position_ms)=0;
 virtual void close(std::uint64_t clip_id)noexcept=0;
};
// Drives video decoder/render sinks from the same project playhead used by
// audio and subtitles. Decoder implementation remains a pluggable backend.
class MediaTimelineVideoSync {
 struct ActiveVideo {std::uint64_t source_position_ms=0;};
 std::unordered_map<std::uint64_t,ActiveVideo> active_;
 std::uint64_t last_timeline_position_ms_=0;
 std::uint64_t last_seek_revision_=0;
public:
 bool update(const MediaTimelinePlayback& playback,MediaVideoSink& sink){
  std::unordered_map<std::uint64_t,std::uint64_t> desired;
  const auto timeline_position=playback.position_ms();
  const bool discontinuity=playback.seek_revision()!=last_seek_revision_;
  if(playback.playing()){
   for(const auto* clip:playback.active_clips()){
    if(!clip||clip->kind!=MediaClipKind::Video||!clip->asset_id)continue;
    desired.emplace(clip->id,clip->source_in_ms+(timeline_position-clip->start_ms));
   }
  }
  for(const auto& item:active_)if(desired.find(item.first)==desired.end())sink.close(item.first);
  bool ok=true;
  std::unordered_map<std::uint64_t,ActiveVideo> next_active;
  for(const auto& item:desired){
   const auto found=active_.find(item.first);
   if(found==active_.end()){
    const auto* clip=playback.timeline()?playback.timeline()->find(item.first):nullptr;
    if(!clip||!sink.open({clip->id,clip->asset_id,item.second})){ok=false;continue;}
   }else{
    const auto elapsed=timeline_position>=last_timeline_position_ms_?timeline_position-last_timeline_position_ms_:0;
    const auto expected=found->second.source_position_ms+elapsed;
    if((discontinuity||expected!=item.second)&&!sink.seek(item.first,item.second)){
     // Release the old decoder before retrying open on the next update.
     sink.close(item.first);ok=false;continue;
    }
   }
   if(!sink.present(item.first,item.second))ok=false;
   next_active.emplace(item.first,ActiveVideo{item.second});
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
