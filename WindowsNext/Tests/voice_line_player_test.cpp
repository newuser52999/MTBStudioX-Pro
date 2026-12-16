#include "../Source/Core/voice_line_player.hpp"
#include "../Source/Core/dialogue_playback_controller.hpp"
#include <array>
using namespace mtb::audio;
class TestDialogueAudioSource final : public DialogueAudioSource {
public:
    std::size_t loads = 0;
    std::shared_ptr<const VoiceAudioBuffer> load_voice(
        std::uint64_t id) override {
        ++loads;
        if (id != 201U) return {};
        auto audio = std::make_shared<VoiceAudioBuffer>();
        audio->sample_rate = 48000U;
        audio->channels = 1U;
        audio->samples = {0.4f, 0.4f, 0.4f, 0.4f};
        return audio;
    }
};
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
    voice.bind(catalog,mtb::sim_make::EngineId::Fighting,201,AudioClipView{},1)||
    voice.bind(catalog,mtb::sim_make::EngineId::Fighting,201,std::shared_ptr<const VoiceAudioBuffer>{},1)||
    voice.bind(catalog,mtb::sim_make::EngineId::Fighting,201,clip,5))return 3;
 if(mixer.set_bus_gain(AudioBus::Voice,.5f)==false)return 4;
 auto h=voice.speak(1,0);
 if(!h.valid()||mixer.active_voices()!=1||voice.speak(1,2).valid()||voice.speak(-1).valid())return 5;
 std::array<float,8> output{};
 if(!mixer.mix(output.data(),4,48000,2)||output[0]<.24f||output[0]>.26f||mixer.active_voices()!=0)return 6;
 auto h2=voice.speak();if(!h2.valid()||!voice.stop(h2)||voice.stop(h2))return 7;
 // Owned PCM remains alive after the caller releases its reference.
 auto owned=std::make_shared<VoiceAudioBuffer>();
 owned->sample_rate=48000;
 owned->channels=2;
 owned->samples={0.5f,0.5f,0.25f,0.25f};
 std::weak_ptr<const VoiceAudioBuffer> lifetime=owned;
 VoiceLinePlayer owned_voice(&mixer);
 if(!owned_voice.bind(catalog,mtb::sim_make::EngineId::Fighting,201,owned,1.0f))return 11;
 owned.reset();
 if(lifetime.expired()||!owned_voice.bound())return 12;
 auto owned_handle=owned_voice.speak();
 if(!owned_handle.valid())return 13;
 // Clearing/rebinding the editor-side player must not invalidate samples
 // already queued in the real-time mixer.
 owned_voice.clear();
 if(lifetime.expired()||owned_voice.bound())return 14;
 // The Voice bus remains at 0.5; owned PCM must respect that gain.
 std::array<float,4> owned_output{};
 if(!mixer.mix(owned_output.data(),2,48000,2)||
    owned_output[0]<0.24f||owned_output[0]>0.26f||
    mixer.active_voices()!=0)return 15;
 if(!lifetime.expired())return 16;
 DialogueTrack track;
 if(!track.add({1,0,1000,"Preview","en",201}))return 17;
 auto preview=std::make_shared<VoiceAudioBuffer>();
 preview->sample_rate=48000;
 preview->channels=1;
 preview->samples={0.5f,0.5f};
 if(preview_dialogue_cue(track,99,catalog,mtb::sim_make::EngineId::Fighting,preview,mixer).valid())return 18;
 auto preview_handle=preview_dialogue_cue(track,1,catalog,mtb::sim_make::EngineId::Fighting,preview,mixer);
 preview.reset();
 if(!preview_handle.valid()||!mixer.mix(owned_output.data(),2,48000,2)||
    owned_output[0]<0.24f||owned_output[0]>0.26f||mixer.active_voices()!=0)return 19;
 DialogueTrack scheduled_track;
 if(!scheduled_track.add({77,100,300,"Timeline line","en",201}))return 20;
 TestDialogueAudioSource dialogue_source;
 DialoguePlaybackController controller(mixer,catalog,mtb::sim_make::EngineId::Fighting,dialogue_source);
 controller.update(scheduled_track,99);
 if(controller.scheduled_count()!=0||dialogue_source.loads!=0)return 21;
 controller.update(scheduled_track,100);
 if(controller.scheduled_count()!=1||dialogue_source.loads!=1||mixer.active_voices()!=1)return 22;
 controller.update(scheduled_track,150);
 if(controller.scheduled_count()!=1||dialogue_source.loads!=1||mixer.active_voices()!=1)return 23;
 controller.update(scheduled_track,300);
 if(controller.scheduled_count()!=0||mixer.active_voices()!=0)return 24;
 // Backward seeking resets schedule state and allows the cue to play again.
 controller.update(scheduled_track,150);
 if(controller.scheduled_count()!=1||dialogue_source.loads!=2||mixer.active_voices()!=1)return 25;
 controller.stop_all();
 if(controller.scheduled_count()!=0||mixer.active_voices()!=0)return 26;
 VoiceLinePlayer max_gain(&mixer);
 if(!max_gain.bind(catalog,mtb::sim_make::EngineId::Fighting,201,clip,4.0f)||
    max_gain.speak(2.0f).valid()||!max_gain.speak(1.0f).valid())return 10;
 voice.clear();if(voice.bound()||voice.asset_id()!=0||voice.speak().valid())return 8;
 voice.set_mixer(nullptr);if(voice.speak().valid())return 9;
 return 0;
}
