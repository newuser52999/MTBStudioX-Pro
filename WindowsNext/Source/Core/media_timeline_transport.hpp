#pragma once
#include "media_timeline_av_sync.hpp"
#include <cstdint>
namespace mtb::sim_make {
// UI-facing transport facade. The host calls tick from its existing editor
// timer and reads the snapshot to update controls and the playhead display.
struct MediaTransportSnapshot {
 std::uint64_t position_ms=0,duration_ms=0,revision=0;
 bool playing=false,previewing=false;
};
class MediaTimelineTransport final {
 MediaTimelinePlayback* playback_=nullptr;
 MediaTimelineAvSync* outputs_=nullptr;
 MediaAudioSink* audio_=nullptr;
 MediaVideoSink* video_=nullptr;
public:
 MediaTimelineTransport(MediaTimelinePlayback& playback,MediaTimelineAvSync& outputs,
                        MediaAudioSink& audio,MediaVideoSink& video)
  :playback_(&playback),outputs_(&outputs),audio_(&audio),video_(&video){}
 bool play(){return playback_&&playback_->play();}
 void pause(){
  if(!playback_)return;
  playback_->pause();
  if(outputs_&&audio_&&video_)outputs_->update(*playback_,*audio_,*video_);
 }
 void stop(){
  if(!playback_)return;
  playback_->stop();
  if(outputs_&&audio_&&video_)outputs_->stop(*audio_,*video_);
 }
 bool seek(std::uint64_t position_ms){
  if(!playback_||!playback_->seek(position_ms))return false;
  if(outputs_&&audio_&&video_){
   const auto result=outputs_->update(*playback_,*audio_,*video_);
   return result.ok();
  }
  return true;
 }
 MediaTimelineAvUpdate tick(std::uint64_t elapsed_ms){
  if(!playback_||!outputs_||!audio_||!video_)return {false,false};
  playback_->advance(elapsed_ms);
  return outputs_->update(*playback_,*audio_,*video_);
 }
 MediaTransportSnapshot snapshot()const{
  if(!playback_)return {};
  return {playback_->position_ms(),playback_->duration_ms(),
          playback_->seek_revision(),playback_->playing(),playback_->previewing()};
 }
};
} // namespace mtb::sim_make
