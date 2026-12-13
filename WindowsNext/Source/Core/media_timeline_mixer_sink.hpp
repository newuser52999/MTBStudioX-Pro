#pragma once
#include "audio_mixer.hpp"
#include "media_timeline_audio_sync.hpp"
#include <cstdint>
#include <functional>
#include <limits>
#include <unordered_map>
#include <utility>

namespace mtb::audio {
using MediaAudioClipResolver=std::function<bool(std::uint64_t,AudioClipView&)>;
class MediaTimelineMixerSink final:public mtb::sim_make::MediaAudioSink {
 struct ActiveVoice {AudioVoiceHandle handle{};std::uint64_t asset_id=0;};
 AudioMixer* mixer_=nullptr;
 MediaAudioClipResolver resolver_;
 std::unordered_map<std::uint64_t,ActiveVoice> voices_;
 AudioBus bus_=AudioBus::Music;
 float gain_=1.0f;
 bool start_at(std::uint64_t clip_id,std::uint64_t asset_id,std::uint64_t position_ms){
  if(!mixer_||!resolver_||voices_.find(clip_id)!=voices_.end())return false;
  AudioClipView view{};
  if(!resolver_(asset_id,view)||!view.valid())return false;
  if(position_ms>(std::numeric_limits<std::uint64_t>::max)()/view.sample_rate)return false;
  const auto frame=static_cast<std::uint64_t>(position_ms)*view.sample_rate/1000u;
  if(frame>=view.frames)return false;
  const auto handle=mixer_->play_from(view,static_cast<std::size_t>(frame),bus_,gain_,0.0f,false);
  if(!handle.valid())return false;
  voices_.emplace(clip_id,ActiveVoice{handle,asset_id});
  return true;
 }
public:
 MediaTimelineMixerSink(AudioMixer& mixer,MediaAudioClipResolver resolver,
                        AudioBus bus=AudioBus::Music,float gain=1.0f)
  :mixer_(&mixer),resolver_(std::move(resolver)),bus_(bus),gain_(gain){}
 bool start(const mtb::sim_make::MediaAudioCommand& command)override{
  return command.clip_id&&command.asset_id&&start_at(command.clip_id,command.asset_id,command.source_position_ms);
 }
 bool seek(std::uint64_t clip_id,std::uint64_t source_position_ms)override{
  const auto found=voices_.find(clip_id);
  if(found==voices_.end()||!mixer_)return false;
  const auto asset_id=found->second.asset_id;
  mixer_->stop(found->second.handle);
  voices_.erase(found);
  return start_at(clip_id,asset_id,source_position_ms);
 }
 void stop(std::uint64_t clip_id)noexcept override{
  const auto found=voices_.find(clip_id);
  if(found==voices_.end())return;
  if(mixer_)mixer_->stop(found->second.handle);
  voices_.erase(found);
 }
 void stop_all()noexcept{
  for(const auto& item:voices_)if(mixer_)mixer_->stop(item.second.handle);
  voices_.clear();
 }
 std::size_t active_count()const{return voices_.size();}
};
} // namespace mtb::audio
