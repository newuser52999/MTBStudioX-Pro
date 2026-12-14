#pragma once
#include "audio_mixer.hpp"
#include "sim_make_asset_catalog.hpp"
#include <cstdint>
#include <cmath>

namespace mtb::audio {
// Plays imported character dialogue/voice assets through the shared mixer.
// Speech synthesis is a separate provider; this bridge handles playback only.
class VoiceLinePlayer {
 AudioMixer* mixer_=nullptr;
 std::uint64_t asset_id_=0;
 AudioClipView clip_{};
 float gain_=1.0f;
public:
 explicit VoiceLinePlayer(AudioMixer* mixer=nullptr):mixer_(mixer){}
 void set_mixer(AudioMixer* mixer){mixer_=mixer;}
 std::uint64_t asset_id()const{return asset_id_;}
 bool bound()const{return asset_id_!=0&&clip_.valid();}
 bool bind(const sim_make::AssetCatalog& catalog,sim_make::EngineId engine,
           std::uint64_t asset_id,AudioClipView clip,float gain=1.0f){
  const auto* asset=catalog.find(asset_id);
  if(!asset||asset->engine!=engine||asset->kind!=sim_make::AssetKind::Audio||
     asset->state!=sim_make::AssetState::Imported||!clip.valid()||
     !std::isfinite(gain)||gain<0.0f||gain>4.0f)return false;
  asset_id_=asset_id;clip_=clip;gain_=gain;return true;
 }
 AudioVoiceHandle speak(float gain_scale=1.0f,float pan=0.0f)const{
  if(!mixer_||!bound()||!std::isfinite(gain_scale)||gain_scale<0.0f||gain_scale>4.0f||
     !std::isfinite(pan)||pan< -1.0f||pan>1.0f||gain_*gain_scale>4.0f)return {};
  return mixer_->play(clip_,AudioBus::Voice,gain_*gain_scale,pan,false);
 }
 bool stop(AudioVoiceHandle handle){return mixer_&&mixer_->stop(handle);}
 void clear(){asset_id_=0;clip_={};gain_=1.0f;}
};
} // namespace mtb::audio
