#include "../Source/Core/voice_line_player.hpp"
#include <array>
using namespace mtb::audio;
int main(){
 std::array<float,8> pcm{{1,1,.75f,.75f,.5f,.5f,.25f,.25f}};
 mtb::sim_make::AssetCatalog catalog;
 if(!catalog.add({201,mtb::sim_make::EngineId::Fighting,mtb::sim_make::AssetKind::Audio,"Hero dialogue","Audio/hero_line.wav","sha256:voice",mtb::sim_make::AssetState::Imported})||
    !catalog.add({202,mtb::sim_make::EngineId::Fighting,mtb::sim_make::AssetKind::Audio,"Pending line","Audio/pending.wav","",mtb::sim_make::AssetState::Pending})||
    !catalog.add({203,mtb::sim_make::EngineId::Platformer,mtb::sim_make::AssetKind::Audio,"Other engine","Audio/other.wav","sha256:other",mtb::sim_make::AssetState::Imported})||
    !catalog.add({204,mtb::sim_make::EngineId::Fighting,mtb::sim_make::AssetKind::Character,"Not audio","Characters/hero.glb","sha256:model",mtb::sim_make::AssetState::Imported}))return 1;
 AudioMixer mixer;VoiceLinePlayer voice(&mixer);
 const AudioClipView clip{pcm.data(),4,48000,2};
 if(!voice.bind(catalog,mtb::sim_make::EngineId::Fighting,201,clip,.5f)||!voice.bound()||voice.asset_id()!=201)return 2;
 if(voice.bind(catalog,mtb::sim_make::EngineId::Fighting,202,clip)||
    voice.bind(catalog,mtb::sim_make::EngineId::Fighting,203,clip)||
    voice.bind(catalog,mtb::sim_make::EngineId::Fighting,204,clip)||
    voice.bind(catalog,mtb::sim_make::EngineId::Fighting,201,{},1)||
    voice.bind(catalog,mtb::sim_make::EngineId::Fighting,201,clip,5))return 3;
 if(mixer.set_bus_gain(AudioBus::Voice,.5f)==false)return 4;
 auto h=voice.speak(1,0);
 if(!h.valid()||mixer.active_voices()!=1||voice.speak(1,2).valid()||voice.speak(-1).valid())return 5;
 std::array<float,8> output{};
 if(!mixer.mix(output.data(),4,48000,2)||output[0]<.24f||output[0]>.26f||mixer.active_voices()!=0)return 6;
 auto h2=voice.speak();if(!h2.valid()||!voice.stop(h2)||voice.stop(h2))return 7;
 VoiceLinePlayer max_gain(&mixer);
 if(!max_gain.bind(catalog,mtb::sim_make::EngineId::Fighting,201,clip,4.0f)||
    max_gain.speak(2.0f).valid()||!max_gain.speak(1.0f).valid())return 10;
 voice.clear();if(voice.bound()||voice.asset_id()!=0||voice.speak().valid())return 8;
 voice.set_mixer(nullptr);if(voice.speak().valid())return 9;
 return 0;
}
