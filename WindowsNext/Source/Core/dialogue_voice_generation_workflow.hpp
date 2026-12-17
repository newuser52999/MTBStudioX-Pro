#pragma once

#include "character_voice_assignment.hpp"
#include "dialogue_track.hpp"
#include "dialogue_voice_binding.hpp"
#include "voice_generation_workflow.hpp"

#include <cstdint>
#include <filesystem>
#include <string>

namespace mtb::audio {

struct DialogueVoiceGenerationOutcome final {
    bool generated = false;
    bool assigned = false;
    bool cue_updated = false;
    bool used_online = false;
    std::uint64_t voice_asset_id = 0;
};

// Control-thread workflow. The character is validated before spending time on
// synthesis. A successfully generated asset is retained even if a later cue
// update fails, so it remains reusable rather than deleting project data.
inline DialogueVoiceGenerationOutcome generate_assign_dialogue_voice(
    const SpeechGenerationService& service,
    const SpeechRequest& request,
    const std::filesystem::path& project_root,
    std::uint64_t voice_asset_id,
    const std::string& voice_name,
    sim_make::EngineId engine,
    std::uint64_t character_asset_id,
    std::uint64_t cue_id,
    const VoiceParameters& parameters,
    sim_make::AssetCatalog& catalog,
    character::CharacterVoiceAssignments& assignments,
    DialogueTrack& track)
{
    DialogueVoiceGenerationOutcome outcome;
    const auto* character_asset = catalog.find(character_asset_id);
    const auto* cue = track.find(cue_id);
    if (!character_asset || character_asset->engine != engine ||
        character_asset->kind != sim_make::AssetKind::Character ||
        character_asset->state != sim_make::AssetState::Imported ||
        !cue || cue->text.empty() || cue->start_ms >= cue->end_ms ||
        !parameters.valid() || voice_asset_id == 0U ||
        catalog.find(voice_asset_id) != nullptr) {
        return outcome;
    }

    const auto generated = generate_voice_asset(
        service, request, project_root, voice_asset_id, voice_name,
        engine, catalog);
    outcome.used_online = generated.used_online;
    if (!generated.saved) return outcome;
    outcome.generated = true;
    outcome.voice_asset_id = generated.asset_id;

    const auto* previous = assignments.find(character_asset_id);
    const bool had_previous = previous != nullptr;
    character::VoiceAssignment previous_copy{};
    if (had_previous) previous_copy = *previous;

    if (!assignments.assign(character_asset_id, generated.asset_id,
                            engine, parameters, catalog)) {
        return outcome;
    }
    outcome.assigned = true;

    DialogueCue updated = *cue;
    updated.voice_asset_id = generated.asset_id;
    if (!track.update(std::move(updated))) {
        if (had_previous) {
            assignments.assign(previous_copy.character_asset_id,
                               previous_copy.voice_asset_id, engine,
                               previous_copy.parameters, catalog);
        } else {
            assignments.remove(character_asset_id);
        }
        outcome.assigned = false;
        return outcome;
    }

    outcome.cue_updated = true;
    return outcome;
}

} // namespace mtb::audio
