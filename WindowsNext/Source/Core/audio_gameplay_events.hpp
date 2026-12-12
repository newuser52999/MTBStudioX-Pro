#pragma once
#include "audio_event_router.hpp"

namespace mtb::audio {
// Semantic gameplay-facing facade. Gameplay code calls these named methods
// instead of depending on raw event IDs or mixer buses.
class GameplayAudioEvents {
 AudioEventRouter* router_=nullptr;
 AudioVoiceHandle emit(SpecialistAudioEngine engine,SoundEvent event,float gain=1.0f,float pan=0.0f){
  return router_?router_->trigger(engine,event,gain,pan):AudioVoiceHandle{};
 }
public:
 explicit GameplayAudioEvents(AudioEventRouter* router=nullptr):router_(router){}
 void set_router(AudioEventRouter* router){router_=router;}
 AudioVoiceHandle fighting_strike(float gain=1,float pan=0){return emit(SpecialistAudioEngine::Fighting,SoundEvent::FightingStrike,gain,pan);}
 AudioVoiceHandle fighting_combo(float gain=1,float pan=0){return emit(SpecialistAudioEngine::Fighting,SoundEvent::FightingCombo,gain,pan);}
 AudioVoiceHandle fighting_finisher(float gain=1,float pan=0){return emit(SpecialistAudioEngine::Fighting,SoundEvent::FightingFinisher,gain,pan);}
 AudioVoiceHandle fighting_block(float gain=1,float pan=0){return emit(SpecialistAudioEngine::Fighting,SoundEvent::FightingBlock,gain,pan);}
 AudioVoiceHandle fighting_damage(float gain=1,float pan=0){return emit(SpecialistAudioEngine::Fighting,SoundEvent::FightingDamage,gain,pan);}
 AudioVoiceHandle fighting_stage_hazard(float gain=1,float pan=0){return emit(SpecialistAudioEngine::Fighting,SoundEvent::FightingStageHazard,gain,pan);}
 AudioVoiceHandle platformer_jump(float gain=1,float pan=0){return emit(SpecialistAudioEngine::Platformer,SoundEvent::PlatformerJump,gain,pan);}
 AudioVoiceHandle platformer_land(float gain=1,float pan=0){return emit(SpecialistAudioEngine::Platformer,SoundEvent::PlatformerLand,gain,pan);}
 AudioVoiceHandle platformer_collect(float gain=1,float pan=0){return emit(SpecialistAudioEngine::Platformer,SoundEvent::PlatformerCollect,gain,pan);}
 AudioVoiceHandle platformer_transform(float gain=1,float pan=0){return emit(SpecialistAudioEngine::Platformer,SoundEvent::PlatformerTransform,gain,pan);}
 AudioVoiceHandle platformer_ability(float gain=1,float pan=0){return emit(SpecialistAudioEngine::Platformer,SoundEvent::PlatformerAbility,gain,pan);}
 AudioVoiceHandle platformer_enemy_hit(float gain=1,float pan=0){return emit(SpecialistAudioEngine::Platformer,SoundEvent::PlatformerEnemyHit,gain,pan);}
 AudioVoiceHandle horror_door(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SurvivalHorror,SoundEvent::HorrorDoor,gain,pan);}
 AudioVoiceHandle horror_threat(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SurvivalHorror,SoundEvent::HorrorThreat,gain,pan);}
 AudioVoiceHandle horror_ambience(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SurvivalHorror,SoundEvent::HorrorAmbience,gain,pan);}
 AudioVoiceHandle horror_footstep(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SurvivalHorror,SoundEvent::HorrorFootstep,gain,pan);}
 AudioVoiceHandle horror_item_pickup(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SurvivalHorror,SoundEvent::HorrorItemPickup,gain,pan);}
 AudioVoiceHandle horror_puzzle(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SurvivalHorror,SoundEvent::HorrorPuzzle,gain,pan);}
 AudioVoiceHandle horror_heartbeat(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SurvivalHorror,SoundEvent::HorrorHeartbeat,gain,pan);}
 AudioVoiceHandle horror_enemy_attack(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SurvivalHorror,SoundEvent::HorrorEnemyAttack,gain,pan);}
 AudioVoiceHandle sim_make_transit(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SimMake,SoundEvent::SimMakeTransit,gain,pan);}
 AudioVoiceHandle sim_make_construction(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SimMake,SoundEvent::SimMakeConstruction,gain,pan);}
 AudioVoiceHandle sim_make_alert(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SimMake,SoundEvent::SimMakeAlert,gain,pan);}
 AudioVoiceHandle sim_make_station(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SimMake,SoundEvent::SimMakeStation,gain,pan);}
 AudioVoiceHandle sim_make_vehicle(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SimMake,SoundEvent::SimMakeVehicle,gain,pan);}
 AudioVoiceHandle sim_make_budget_alert(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SimMake,SoundEvent::SimMakeBudgetAlert,gain,pan);}
 AudioVoiceHandle sim_make_milestone(float gain=1,float pan=0){return emit(SpecialistAudioEngine::SimMake,SoundEvent::SimMakeMilestone,gain,pan);}
};
} // namespace mtb::audio
