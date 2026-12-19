#include "../Source/Core/dialogue_voice_binding.hpp"

int main()
{
    using namespace mtb::audio;
    using namespace mtb::character;
    using namespace mtb::sim_make;

    AssetCatalog assets;
    if (!assets.add({100U, EngineId::Fighting, AssetKind::Character,
                     "Hero", "Characters/hero.glb", "hero-hash",
                     AssetState::Imported}) ||
        !assets.add({101U, EngineId::Fighting, AssetKind::Character,
                     "Villain", "Characters/villain.glb", "villain-hash",
                     AssetState::Imported}) ||
        !assets.add({200U, EngineId::Fighting, AssetKind::Audio,
                     "Hero voice", "Assets/Audio/Voice/voice_200.wav",
                     "voice-hash", AssetState::Imported}) ||
        !assets.add({201U, EngineId::Platformer, AssetKind::Audio,
                     "Other engine", "Assets/Audio/other.wav",
                     "other-hash", AssetState::Imported}) ||
        !assets.add({202U, EngineId::Fighting, AssetKind::Audio,
                     "Pending voice", "Assets/Audio/pending.wav",
                     "", AssetState::Pending})) {
        return 1;
    }

    CharacterVoiceAssignments assignments;
    VoiceParameters parameters;
    parameters.pitch_semitones = -2.0f;
    parameters.speed = 1.25f;
    parameters.volume = 0.65f;
    if (!assignments.assign(100U, 200U, EngineId::Fighting,
                            parameters, assets)) {
        return 2;
    }

    DialogueVoiceBinding binding;
    if (!resolve_dialogue_voice(100U, EngineId::Fighting,
                                assignments, assets, binding) ||
        binding.character_asset_id != 100U ||
        binding.voice_asset_id != 200U ||
        binding.parameters.pitch_semitones != -2.0f ||
        binding.parameters.speed != 1.25f ||
        binding.parameters.volume != 0.65f) {
        return 3;
    }

    DialogueCue cue{1U, 1000U, 2500U, "Welcome back", "en-AU", 0U};
    if (!attach_dialogue_voice(cue, 100U, EngineId::Fighting,
                               assignments, assets, binding) ||
        cue.voice_asset_id != 200U ||
        cue.text != "Welcome back" ||
        cue.start_ms != 1000U || cue.end_ms != 2500U ||
        cue.locale != "en-AU") {
        return 4;
    }

    // Failed resolution must not replace a pre-existing cue voice or result.
    cue.voice_asset_id = 999U;
    const auto previous_voice = binding.voice_asset_id;
    if (attach_dialogue_voice(cue, 999U, EngineId::Fighting,
                              assignments, assets, binding) ||
        cue.voice_asset_id != 999U ||
        binding.voice_asset_id != previous_voice) {
        return 5;
    }

    if (assignments.assign(101U, 201U, EngineId::Fighting,
                           parameters, assets) ||
        assignments.assign(101U, 202U, EngineId::Fighting,
                           parameters, assets) ||
        resolve_dialogue_voice(101U, EngineId::Fighting,
                               assignments, assets, binding)) {
        return 6;
    }

    // Wrong engine and malformed cue data are rejected.
    if (resolve_dialogue_voice(100U, EngineId::Platformer,
                              assignments, assets, binding)) {
        return 7;
    }
    cue.start_ms = cue.end_ms;
    if (attach_dialogue_voice(cue, 100U, EngineId::Fighting,
                              assignments, assets, binding)) {
        return 8;
    }

    return 0;
}
