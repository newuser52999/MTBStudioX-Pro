#pragma once
#include "media_timeline_playback.hpp"
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace mtb::sim_make {
struct MediaAudioCommand {
 std::uint64_t clip_id=0,asset_id=0,source_position_ms=0;
};
class MediaAudioSink {
public:
 virtual ~MediaAudioSink()=default;
 virtual bool start(const MediaAudioCommand& command)=0;
 virtual bool seek(std::uint64_t clip_id,std::uint64_t source_position_ms)=0;
 virtual void stop(std::uint64_t clip_id)noexcept=0;
};
// Bridges the shared playhead to an audio backend. It schedules only audio
// clips and keeps source time aligned after seeks and timeline jumps.
class MediaTimelineAudioSync {
 struct ActiveAudio {std::uint64_t source_position_ms=0;};
 std::unordered_map<std::uint64_t,ActiveAudio> active_;
 std::uint64_t last_timeline_position_ms_=0;
 std::uint64_t last_seek_revision_=0;
public:
 bool update(const MediaTimelinePlayback& playback,MediaAudioSink& sink){
  std::unordered_map<std::uint64_t,std::uint64_t> desired;
  const auto timeline_position=playback.position_ms();
  const bool discontinuity=playback.seek_revision()!=last_seek_revision_;
  if(playback.playing()){
   for(const auto* clip:playback.active_clips()){
    if(!clip||clip->kind!=MediaClipKind::Audio||!clip->asset_id)continue;
    desired.emplace(clip->id,clip->source_in_ms+(playback.position_ms()-clip->start_ms));
   }
  }
  for(const auto& item:active_){
   if(desired.find(item.first)==desired.end())sink.stop(item.first);
  }
  bool ok=true;
  std::unordered_map<std::uint64_t,ActiveAudio> next_active;
  for(const auto& item:desired){
   auto found=active_.find(item.first);
   if(found==active_.end()){
    const auto* clip=playback.timeline()?playback.timeline()->find(item.first):nullptr;
    if(!clip||!sink.start({clip->id,clip->asset_id,item.second})){ok=false;continue;}
    next_active.emplace(item.first,ActiveAudio{item.second});
   }else{
    const auto elapsed=timeline_position>=last_timeline_position_ms_?timeline_position-last_timeline_position_ms_:0;
    const auto expected=found->second.source_position_ms+elapsed;
    if((discontinuity||expected!=item.second)&&!sink.seek(item.first,item.second)){
     // A failed seek may have destroyed the voice. Restart at the next playhead update.
     sink.stop(item.first);ok=false;
    }else next_active.emplace(item.first,ActiveAudio{item.second});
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
