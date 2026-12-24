#include "../Source/Core/character_voice_assignment.hpp"

#include <sstream>

int main()
{
    using namespace mtb::character;
    using namespace mtb::audio;
    using namespace mtb::sim_make;

    AssetCatalog assets;
    if (!assets.add({100U, EngineId::Fighting, AssetKind::Character,
                     "Hero", "Characters/hero.glb", "model-hash",
                     AssetState::Imported}) ||
        !assets.add({101U, EngineId::Fighting, AssetKind::Character,
                     "Villain", "Characters/villain.glb", "model-hash-2",
                     AssetState::Imported}) ||
        !assets.add({200U, EngineId::Fighting, AssetKind::Audio,
                     "Hero voice", "Assets/Audio/Voice/voice_200.wav",
                     "voice-hash", AssetState::Imported}) ||
        !assets.add({201U, EngineId::Fighting, AssetKind::Audio,
                     "Alternate voice", "Assets/Audio/Voice/voice_201.wav",
                     "voice-hash-2", AssetState::Imported}) ||
        !assets.add({202U, EngineId::Fighting, AssetKind::Audio,
                     "Pending voice", "Assets/Audio/Voice/pending.wav",
                     "", AssetState::Pending}) ||
        !assets.add({300U, EngineId::Platformer, AssetKind::Audio,
                     "Other engine voice", "Assets/Audio/other.wav",
                     "other-hash", AssetState::Imported})) {
        return 1;
    }

    CharacterVoiceAssignments assignments;
    VoiceParameters parameters;
    parameters.pitch_semitones = 2.0f;
    parameters.speed = 1.1f;
    parameters.volume = 0.8f;

    if (!assignments.assign(100U, 200U, EngineId::Fighting,
                            parameters, assets)) {
        return 2;
    }
    const auto* hero = assignments.find(100U);
    if (!hero || hero->voice_asset_id != 200U ||
        hero->parameters.pitch_semitones != 2.0f ||
        hero->parameters.speed != 1.1f ||
        hero->parameters.volume != 0.8f) {
        return 3;
    }

    // Reassignment replaces the previous voice for this character.
    if (!assignments.assign(100U, 201U, EngineId::Fighting,
                            VoiceParameters{}, assets) ||
        assignments.records().size() != 1U ||
        assignments.find(100U)->voice_asset_id != 201U) {
        return 4;
    }

    // A voice may be shared by multiple characters.
    if (!assignments.assign(101U, 201U, EngineId::Fighting,
                            parameters, assets) ||
        assignments.records().size() != 2U) {
        return 5;
    }

    // Reject wrong asset kinds, pending assets, wrong engine and bad IDs.
    if (assignments.assign(200U, 201U, EngineId::Fighting,
                           parameters, assets) ||
        assignments.assign(100U, 202U, EngineId::Fighting,
                           parameters, assets) ||
        assignments.assign(100U, 300U, EngineId::Fighting,
                           parameters, assets) ||
        assignments.assign(999U, 201U, EngineId::Fighting,
                           parameters, assets)) {
        return 6;
    }

    auto invalid = parameters;
    invalid.pitch_semitones = 99.0f;
    if (assignments.assign(100U, 200U, EngineId::Fighting,
                           invalid, assets) ||
        assignments.find(100U)->voice_asset_id != 201U) {
        return 7;
    }

    std::ostringstream saved;
    if (!assignments.save(saved)) {
        return 8;
    }

    CharacterVoiceAssignments reopened;
    std::istringstream input(saved.str());
    if (!reopened.load(input, EngineId::Fighting, assets) ||
        reopened.records().size() != 2U ||
        reopened.find(100U)->voice_asset_id != 201U ||
        reopened.find(101U)->voice_asset_id != 201U ||
        reopened.find(101U)->parameters.pitch_semitones != 2.0f) {
        return 9;
    }

    // Invalid/truncated data must not partially replace existing assignments.
    const auto previous_count = reopened.records().size();
    std::istringstream truncated(
        "MTB_CHARACTER_VOICES_1 1\n100 201 0.0 1.0");
    if (reopened.load(truncated, EngineId::Fighting, assets) ||
        reopened.records().size() != previous_count ||
        reopened.find(101U) == nullptr) {
        return 10;
    }

    std::istringstream duplicate(
        "MTB_CHARACTER_VOICES_1 2\n"
        "100 201 0 1 1\n"
        "100 200 0 1 1\n");
    if (reopened.load(duplicate, EngineId::Fighting, assets) ||
        reopened.records().size() != previous_count) {
        return 11;
    }

    std::istringstream wrong_engine(saved.str());
    if (reopened.load(wrong_engine, EngineId::Platformer, assets) ||
        reopened.records().size() != previous_count) {
        return 12;
    }

    if (!reopened.remove(100U) || reopened.remove(100U) ||
        reopened.find(100U) != nullptr || reopened.records().size() != 1U) {
        return 13;
    }

    std::ostringstream empty_saved;
    CharacterVoiceAssignments empty;
    if (!empty.save(empty_saved)) {
        return 14;
    }
    std::istringstream empty_input(empty_saved.str());
    CharacterVoiceAssignments empty_reopened;
    if (!empty_reopened.load(empty_input, EngineId::Fighting, assets) ||
        !empty_reopened.records().empty()) {
        return 15;
    }

    return 0;
}
