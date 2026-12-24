#pragma once

#include "character_voice_assignment.hpp"
#include "dialogue_track.hpp"
#include "sim_make_asset_catalog.hpp"
#include "voice_parameters.hpp"

#include <cstdint>

namespace mtb::audio {

struct DialogueVoiceBinding final {
    std::uint64_t character_asset_id = 0;
    std::uint64_t voice_asset_id = 0;
    VoiceParameters parameters{};
};

// Resolves a dialogue speaker's character assignment at use time. The
// AssetCatalog is rechecked so deleted, pending or cross-engine assets cannot
// be played merely because an old assignment file still references them.
inline bool resolve_dialogue_voice(
    std::uint64_t character_asset_id,
    sim_make::EngineId engine,
    const character::CharacterVoiceAssignments& assignments,
    const sim_make::AssetCatalog& assets,
    DialogueVoiceBinding& result)
{
    const auto* assignment = assignments.find(character_asset_id);
    if (!assignment || character_asset_id == 0U ||
        assignment->voice_asset_id == 0U ||
        !assignment->parameters.valid()) {
        return false;
    }

    const auto* character_asset = assets.find(character_asset_id);
    const auto* voice_asset = assets.find(assignment->voice_asset_id);
    if (!character_asset || !voice_asset ||
        character_asset->engine != engine ||
        voice_asset->engine != engine ||
        character_asset->kind != sim_make::AssetKind::Character ||
        voice_asset->kind != sim_make::AssetKind::Audio ||
        character_asset->state != sim_make::AssetState::Imported ||
        voice_asset->state != sim_make::AssetState::Imported) {
        return false;
    }

    result.character_asset_id = character_asset_id;
    result.voice_asset_id = assignment->voice_asset_id;
    result.parameters = assignment->parameters;
    return true;
}

// Attach the resolved voice to a cue without changing its timing, text or
// locale. A failed lookup leaves the cue untouched.
inline bool attach_dialogue_voice(
    DialogueCue& cue,
    std::uint64_t character_asset_id,
    sim_make::EngineId engine,
    const character::CharacterVoiceAssignments& assignments,
    const sim_make::AssetCatalog& assets,
    DialogueVoiceBinding& result)
{
    DialogueVoiceBinding next;
    if (cue.id == 0U || cue.text.empty() ||
        cue.start_ms >= cue.end_ms ||
        !resolve_dialogue_voice(character_asset_id, engine,
                                assignments, assets, next)) {
        return false;
    }

    cue.voice_asset_id = next.voice_asset_id;
    result = next;
    return true;
}

} // namespace mtb::audio
