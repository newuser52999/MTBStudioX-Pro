#include "../Source/Core/audio_gameplay_events.hpp"
#include <array>
using namespace mtb::audio;
int main(){
 std::array<float,8> samples{{0.5f,0.5f,0.25f,0.25f,0.1f,0.1f,0,0}};
 AudioMixer mixer;AudioEventRouter router(&mixer);GameplayAudioEvents events(&router);
 const AudioClipView clip{samples.data(),4,48000,2};
 if(!router.bind(SpecialistAudioEngine::Fighting,SoundEvent::FightingCombo,clip))return 1;
 if(!router.bind(SpecialistAudioEngine::Fighting,SoundEvent::FightingFinisher,clip))return 2;
 if(!router.bind(SpecialistAudioEngine::Platformer,SoundEvent::PlatformerTransform,clip))return 3;
 if(!router.bind(SpecialistAudioEngine::Platformer,SoundEvent::PlatformerLand,clip))return 4;
 if(!router.bind(SpecialistAudioEngine::SurvivalHorror,SoundEvent::HorrorHeartbeat,clip))return 5;
 if(!router.bind(SpecialistAudioEngine::SurvivalHorror,SoundEvent::HorrorEnemyAttack,clip))return 6;
 if(!router.bind(SpecialistAudioEngine::SimMake,SoundEvent::SimMakeStation,clip))return 7;
 if(!router.bind(SpecialistAudioEngine::SimMake,SoundEvent::SimMakeBudgetAlert,clip))return 8;
 if(!events.fighting_combo().valid()||!events.fighting_finisher().valid())return 9;
 if(!events.platformer_transform().valid()||!events.platformer_land().valid())return 10;
 auto heartbeat=events.horror_heartbeat();if(!heartbeat.valid())return 11;
 if(!events.horror_enemy_attack().valid())return 12;
 if(!events.sim_make_station().valid()||!events.sim_make_budget_alert().valid())return 13;
 if(mixer.active_voices()!=8)return 14;
 std::array<float,8> out{};if(!mixer.mix(out.data(),4,48000,2))return 15;
 if(mixer.active_voices()!=1)return 16; // only the looping heartbeat remains
 if(!mixer.stop(heartbeat)||mixer.active_voices()!=0)return 17;
 GameplayAudioEvents detached; if(detached.fighting_strike().valid())return 18;
 return 0;
}
