#include "../Source/Core/audio_event_router.hpp"
#include <array>
using namespace mtb::audio;
int main(){
 std::array<float,4> samples{{0.5f,0.5f,0.25f,0.25f}};
 AudioMixer mixer;AudioEventRouter router(&mixer);
 if(router.bind(SpecialistAudioEngine::Platformer,SoundEvent::FightingStrike,{samples.data(),2,48000,2}))return 1;
 if(!router.bind(SpecialistAudioEngine::Fighting,SoundEvent::FightingStrike,{samples.data(),2,48000,2},0.8f))return 2;
 if(router.trigger(SpecialistAudioEngine::Platformer,SoundEvent::FightingStrike).valid())return 3;
 auto hit=router.trigger(SpecialistAudioEngine::Fighting,SoundEvent::FightingStrike);
 if(!hit.valid()||mixer.active_voices()!=1)return 4;
 std::array<float,4> out{};if(!mixer.mix(out.data(),2,48000,2)||out[0]<0.39f||out[0]>0.41f)return 5;
 if(!router.bind(SpecialistAudioEngine::SurvivalHorror,SoundEvent::HorrorAmbience,{samples.data(),2,48000,2}))return 6;
 auto ambient=router.trigger(SpecialistAudioEngine::SurvivalHorror,SoundEvent::HorrorAmbience);
 if(!ambient.valid()||mixer.active_voices()!=1)return 7;
 if(!mixer.stop(ambient))return 8;
 if(!router.bind(SpecialistAudioEngine::Global,SoundEvent::UiConfirm,{samples.data(),2,48000,2}))return 9;
 auto ui=router.trigger(SpecialistAudioEngine::Platformer,SoundEvent::UiConfirm);if(!ui.valid())return 10;
 router.clear();if(router.trigger(SpecialistAudioEngine::Fighting,SoundEvent::FightingStrike).valid())return 11;
 return 0;
}
