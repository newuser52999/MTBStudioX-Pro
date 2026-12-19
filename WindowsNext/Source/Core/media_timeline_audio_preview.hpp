#pragma once
#include "media_timeline_mixer_sink.hpp"
#include "wav_decoder.hpp"

namespace mtb::audio {
// Keep decoded PCM alive until all timeline voices have stopped.
// The caller owns the mixer and serializes access with rendering.
class MediaTimelineAudioPreview {
 std::unordered_map<std::uint64_t,DecodedWav> assets_;
 sim_make::MediaTimelineAudioSync sync_;
 MediaTimelineMixerSink sink_;

 static AudioClipView view(const DecodedWav& clip){
  const auto channels=clip.format.channels;
  if(!channels||clip.samples.size()%channels)return {};
  return {clip.samples.data(),clip.samples.size()/channels,clip.format.sample_rate,channels};
 }
public:
 explicit MediaTimelineAudioPreview(AudioMixer& mixer)
  :sink_(mixer,[this](std::uint64_t id,AudioClipView& out){
   const auto found=assets_.find(id);
   if(found==assets_.end())return false;
   out=view(found->second);
   return true;
  }){}
 MediaTimelineAudioPreview(const MediaTimelineAudioPreview&)=delete;
 MediaTimelineAudioPreview& operator=(const MediaTimelineAudioPreview&)=delete;
 ~MediaTimelineAudioPreview(){stop();}
 bool add_asset(std::uint64_t id,DecodedWav&& clip){
  return id&&view(clip).valid()&&assets_.try_emplace(id,std::move(clip)).second;
 }
 bool add_stream(std::uint64_t id,const std::filesystem::path& path){
  return sink_.register_wav(id,path);
 }
 std::size_t stream_count()const{return sink_.stream_count();}
 bool update(const sim_make::MediaTimelinePlayback& clock){return sync_.update(clock,sink_)&&sink_.healthy();}
 void stop()noexcept{sync_.stop_all(sink_);sink_.stop_all();}
 void reset()noexcept{stop();assets_.clear();sink_.clear_recordings();}
};
}
