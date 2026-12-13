#pragma once
#include "audio_mixer.hpp"
#include <array>
#include <cstdint>
#include <cstddef>
#include <cmath>

namespace mtb::audio {
enum class SpecialistAudioEngine : std::uint8_t { Fighting, Platformer, SurvivalHorror, SimMake, Global };
enum class SoundEvent : std::uint8_t {
 FightingStrike, FightingFinisher, FightingStageHazard, FightingCombo, FightingBlock, FightingDamage,
 PlatformerJump, PlatformerLand, PlatformerCollect, PlatformerTransform, PlatformerAbility, PlatformerEnemyHit,
 HorrorDoor, HorrorThreat, HorrorAmbience, HorrorFootstep, HorrorItemPickup, HorrorPuzzle, HorrorHeartbeat, HorrorEnemyAttack,
 SimMakeTransit, SimMakeConstruction, SimMakeAlert, SimMakeStation, SimMakeVehicle, SimMakeBudgetAlert, SimMakeMilestone,
 UiConfirm, UiCancel, Count
};
struct SoundEventDefinition {SpecialistAudioEngine engine;AudioBus bus;bool loop;};
class AudioEventRouter {
 static constexpr std::size_t event_count=static_cast<std::size_t>(SoundEvent::Count);
 struct Binding {AudioClipView clip{};float gain=1;bool configured=false;};
 std::array<Binding,event_count> bindings_{};
 AudioMixer* mixer_=nullptr;
 static constexpr SoundEventDefinition definition(SoundEvent e){
  switch(e){
   case SoundEvent::FightingStrike:return {SpecialistAudioEngine::Fighting,AudioBus::Effects,false};
   case SoundEvent::FightingFinisher:return {SpecialistAudioEngine::Fighting,AudioBus::Effects,false};
   case SoundEvent::FightingStageHazard:return {SpecialistAudioEngine::Fighting,AudioBus::Ambience,false};
   case SoundEvent::FightingCombo:return {SpecialistAudioEngine::Fighting,AudioBus::Effects,false};
   case SoundEvent::FightingBlock:return {SpecialistAudioEngine::Fighting,AudioBus::Effects,false};
   case SoundEvent::FightingDamage:return {SpecialistAudioEngine::Fighting,AudioBus::Voice,false};
   case SoundEvent::PlatformerJump:return {SpecialistAudioEngine::Platformer,AudioBus::Effects,false};
   case SoundEvent::PlatformerLand:return {SpecialistAudioEngine::Platformer,AudioBus::Effects,false};
   case SoundEvent::PlatformerCollect:return {SpecialistAudioEngine::Platformer,AudioBus::Effects,false};
   case SoundEvent::PlatformerTransform:return {SpecialistAudioEngine::Platformer,AudioBus::Effects,false};
   case SoundEvent::PlatformerAbility:return {SpecialistAudioEngine::Platformer,AudioBus::Effects,false};
   case SoundEvent::PlatformerEnemyHit:return {SpecialistAudioEngine::Platformer,AudioBus::Voice,false};
   case SoundEvent::HorrorDoor:return {SpecialistAudioEngine::SurvivalHorror,AudioBus::Effects,false};
   case SoundEvent::HorrorThreat:return {SpecialistAudioEngine::SurvivalHorror,AudioBus::Voice,false};
   case SoundEvent::HorrorAmbience:return {SpecialistAudioEngine::SurvivalHorror,AudioBus::Ambience,true};
   case SoundEvent::HorrorFootstep:return {SpecialistAudioEngine::SurvivalHorror,AudioBus::Effects,false};
   case SoundEvent::HorrorItemPickup:return {SpecialistAudioEngine::SurvivalHorror,AudioBus::Effects,false};
   case SoundEvent::HorrorPuzzle:return {SpecialistAudioEngine::SurvivalHorror,AudioBus::Effects,false};
   case SoundEvent::HorrorHeartbeat:return {SpecialistAudioEngine::SurvivalHorror,AudioBus::Ambience,true};
   case SoundEvent::HorrorEnemyAttack:return {SpecialistAudioEngine::SurvivalHorror,AudioBus::Voice,false};
   case SoundEvent::SimMakeTransit:return {SpecialistAudioEngine::SimMake,AudioBus::Effects,false};
   case SoundEvent::SimMakeConstruction:return {SpecialistAudioEngine::SimMake,AudioBus::Effects,false};
   case SoundEvent::SimMakeAlert:return {SpecialistAudioEngine::SimMake,AudioBus::UI,false};
   case SoundEvent::SimMakeStation:return {SpecialistAudioEngine::SimMake,AudioBus::Effects,false};
   case SoundEvent::SimMakeVehicle:return {SpecialistAudioEngine::SimMake,AudioBus::Effects,false};
   case SoundEvent::SimMakeBudgetAlert:return {SpecialistAudioEngine::SimMake,AudioBus::UI,false};
   case SoundEvent::SimMakeMilestone:return {SpecialistAudioEngine::SimMake,AudioBus::UI,false};
   case SoundEvent::UiConfirm:return {SpecialistAudioEngine::Global,AudioBus::UI,false};
   case SoundEvent::UiCancel:return {SpecialistAudioEngine::Global,AudioBus::UI,false};
   default:return {SpecialistAudioEngine::Fighting,AudioBus::Effects,false};
  }
 }
public:
 explicit AudioEventRouter(AudioMixer* mixer=nullptr):mixer_(mixer){}
 void set_mixer(AudioMixer* mixer){mixer_=mixer;}
 bool bind(SpecialistAudioEngine engine,SoundEvent event,AudioClipView clip,float gain=1.0f){
  const auto i=static_cast<std::size_t>(event);
  if(i>=event_count||(definition(event).engine!=engine&&definition(event).engine!=SpecialistAudioEngine::Global)||!clip.valid()||!std::isfinite(gain)||gain<0||gain>4)return false;
  bindings_[i]={clip,gain,true};return true;
 }
 AudioVoiceHandle trigger(SpecialistAudioEngine engine,SoundEvent event,float gain_scale=1.0f,float pan=0.0f){
  const auto i=static_cast<std::size_t>(event);
  if(!mixer_||i>=event_count||(definition(event).engine!=engine&&definition(event).engine!=SpecialistAudioEngine::Global)||!bindings_[i].configured||
     !std::isfinite(gain_scale)||gain_scale<0||gain_scale>4)return {};
  const auto d=definition(event);const auto& b=bindings_[i];
  return mixer_->play(b.clip,d.bus,b.gain*gain_scale,pan,d.loop);
 }
 void clear(){for(auto& b:bindings_)b=Binding{};}
};
} // namespace mtb::audio
