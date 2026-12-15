#pragma once
#include "dialogue_track.hpp"
#include "voice_line_player.hpp"

namespace mtb::audio {
// Single-cue preview on the mixer-owning thread. Caller supplies decoded
// project audio. Timeline scheduling and device output remain separate.
inline AudioVoiceHandle preview_dialogue_cue(
    const DialogueTrack& track, std::uint64_t cue_id,
    const sim_make::AssetCatalog& catalog, sim_make::EngineId engine,
    std::shared_ptr<const VoiceAudioBuffer> audio, AudioMixer& mixer,
    float gain = 1.0f)
{
    const auto* cue = track.find(cue_id);
    if (!cue || cue->voice_asset_id == 0U) return {};
    VoiceLinePlayer player(&mixer);
    if (!player.bind(catalog, engine, cue->voice_asset_id,
                     std::move(audio), gain)) return {};
    return player.speak();
}
}
