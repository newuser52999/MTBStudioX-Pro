#pragma once
#include "audio_mixer.hpp"
#include "audio_stream_player.hpp"
#include <memory>
#include "media_timeline_audio_sync.hpp"
#include <cstdint>
#include <functional>
#include <limits>
#include <unordered_map>
#include <utility>

namespace mtb::audio {
using MediaAudioClipResolver=std::function<bool(std::uint64_t,AudioClipView&)>;
class MediaTimelineMixerSink final:public mtb::sim_make::MediaAudioSink {
 struct ActiveVoice {
  AudioVoiceHandle handle{};
  std::uint64_t asset_id=0,end_ms=0,origin_ms=0;
  std::unique_ptr<AudioStreamPlayer> player;
 };
 struct Recording {std::filesystem::path path;unsigned channels,rate;};
 std::unordered_map<std::uint64_t,Recording> recordings_;
 AudioMixer* mixer_=nullptr;
 MediaAudioClipResolver resolver_;
 std::unordered_map<std::uint64_t,ActiveVoice> voices_;
 AudioBus bus_=AudioBus::Music;
 float gain_=1.0f;
 bool start_at(std::uint64_t clip_id,std::uint64_t asset_id,std::uint64_t position_ms,std::uint64_t end_ms){
  if(!mixer_||voices_.count(clip_id))return false;
  ActiveVoice voice;
  voice.asset_id=asset_id;
  voice.end_ms=end_ms;
  voice.origin_ms=position_ms;
  const auto file=recordings_.find(asset_id);
  if(file!=recordings_.end()){
   // Each overlapping clip needs its own read cursor and SPSC queue.
   // Keep at least 341 ms queued and prime at least 42 ms even at
   // 192 kHz. Capacity stays bounded independently of recording length.
   const auto scale=file->second.rate>96000?4u:file->second.rate>48000?2u:1u;
   voice.player=std::make_unique<AudioStreamPlayer>(16384u*scale,2048u*scale,file->second.channels);
   if(!voice.player->start(file->second.path,position_ms,end_ms))return false;
  }
  // Insert the owner before publishing its buffer to the mixer.
  auto it=voices_.emplace(clip_id,std::move(voice)).first;
  if(it->second.player){
   auto& slot=it->second;
   slot.handle=mixer_->play_stream(slot.player->buffer(),slot.player->sample_rate(),bus_,gain_);
  }else{
   AudioClipView view{};
   // Reserve the ID against a recursive start. Decoder callbacks may
   // throw, stop playback, or rehash voices_ by queuing another clip.
   bool resolved=false;
   try{resolved=resolver_&&resolver_(asset_id,view);}
   catch(...){resolved=false;}
   it=voices_.find(clip_id);
   // Cancellation removed our pending entry. A valid handle belongs to
   // a replacement and must not be overwritten or stopped here.
   if(it==voices_.end()||it->second.handle.valid())return false;
   if(resolved&&view.valid()&&
      position_ms<=(std::numeric_limits<std::uint64_t>::max)()/view.sample_rate){
    const auto frame=position_ms*view.sample_rate/1000u;
    // A callback can span the trim point before the next UI timer tick.
    // Bound the view too, so resampling cannot read the excluded tail.
    if(end_ms&&end_ms<=(std::numeric_limits<std::uint64_t>::max)()/view.sample_rate){
     const auto end=end_ms*view.sample_rate/1000u;
     if(end<view.frames)view.frames=static_cast<std::size_t>(end);
    }
    if(frame<view.frames)it->second.handle=mixer_->play_from(view,static_cast<std::size_t>(frame),bus_,gain_,0.0f,false);
   }
  }
  if(it->second.handle.valid())return true;
  voices_.erase(it);
  return false;
 }
public:
 MediaTimelineMixerSink(AudioMixer& mixer,MediaAudioClipResolver resolver,
                        AudioBus bus=AudioBus::Music,float gain=1.0f)
  :mixer_(&mixer),resolver_(std::move(resolver)),bus_(bus),gain_(gain){}
 ~MediaTimelineMixerSink()override{stop_all();}
 bool register_wav(std::uint64_t id,const std::filesystem::path& file){
  WavStreamDecoder decoder;
  if(!id||!decoder.open(file))return false;
  recordings_.insert_or_assign(id,Recording{file,decoder.channels(),decoder.sample_rate()});
  return true;
 }
 void clear_recordings(){recordings_.clear();}
 std::size_t stream_count()const{
  std::size_t count=0;
  for(const auto& entry:voices_)if(entry.second.player)++count;
  return count;
 }
 bool healthy()const{
  for(const auto& entry:voices_)if(entry.second.player&&entry.second.player->failed())return false;
  return true;
 }
 bool start(const mtb::sim_make::MediaAudioCommand& command)override{
  return command.clip_id&&command.asset_id&&start_at(command.clip_id,command.asset_id,command.source_position_ms,command.source_end_ms);
 }
 // A stalled device or decoder can leave a voice behind even when
 // the playhead advanced continuously. Allow one normal UI tick plus
 // jitter. A positive render lead is normal for buffered devices.
 bool behind(std::uint64_t clip_id,std::uint64_t target_ms)const override{
  const auto it=voices_.find(clip_id);
  if(it==voices_.end())return false;
  const auto& voice=it->second;
  std::uint64_t frames=0;
  unsigned rate=0;
  if(!mixer_->cursor(voice.handle,frames,rate))return false;
  const auto initial=voice.player?0:voice.origin_ms*rate/1000;
  if(frames<=initial)return false; // no render yet, e.g. output disabled
  const auto elapsed=frames-initial;
  const auto played_ms=(elapsed/rate)*1000+(elapsed%rate)*1000/rate;
  return target_ms>voice.origin_ms&&target_ms-voice.origin_ms>played_ms+60;
 }
 bool seek(std::uint64_t clip_id,std::uint64_t source_position_ms)override{
  const auto found=voices_.find(clip_id);
  if(found==voices_.end()||!mixer_||!found->second.handle.valid())return false;
  const auto asset_id=found->second.asset_id;
  const auto end_ms=found->second.end_ms;
  mixer_->stop(found->second.handle);
  voices_.erase(found);
  return start_at(clip_id,asset_id,source_position_ms,end_ms);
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
