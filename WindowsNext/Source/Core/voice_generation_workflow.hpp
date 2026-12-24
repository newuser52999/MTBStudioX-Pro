#pragma once
#include "speech_generation_service.hpp"
#include "voice_asset_store.hpp"
#include <utility>

namespace mtb::audio {
struct VoiceGenerationOutcome {
    bool saved = false;
    std::uint64_t asset_id = 0;
    bool used_online = false;
};

// Control-thread operation; provider selection remains in SpeechGenerationService.
inline VoiceGenerationOutcome generate_voice_asset(
    const SpeechGenerationService& service, const SpeechRequest& request,
    const std::filesystem::path& root, std::uint64_t id,
    const std::string& name, sim_make::EngineId engine,
    sim_make::AssetCatalog& catalog)
{
    if (!id || catalog.find(id) || root.empty() || !root.is_absolute() ||
        name.empty() || name.size() > 128U) return {};
    auto generated = service.generate(request);
    VoiceGenerationOutcome outcome{false, 0, generated.used_online};
    if (!generated) return outcome;
    VoiceAudioBuffer buffer;
    buffer.sample_rate = generated.audio.asset.decoded.format.sample_rate;
    buffer.channels = generated.audio.asset.decoded.format.channels;
    buffer.samples = std::move(generated.audio.asset.decoded.samples);
    if (!buffer.valid()) return outcome;
    if (VoiceAssetStore::save(root, id, name, engine, buffer, catalog)) {
        outcome.saved = true;
        outcome.asset_id = id;
    }
    return outcome;
}
}
