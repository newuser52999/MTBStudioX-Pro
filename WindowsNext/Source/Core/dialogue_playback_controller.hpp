#pragma once
#include "dialogue_track.hpp"
#include "voice_line_player.hpp"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace mtb::audio {

// Implemented by the project asset layer. Returned PCM is immutable and must
// remain shared-owned; AudioMixer retains it until playback completes.
class DialogueAudioSource {
public:
    virtual ~DialogueAudioSource() = default;
    virtual std::shared_ptr<const VoiceAudioBuffer> load_voice(
        std::uint64_t voice_asset_id) = 0;
};

class DialoguePlaybackController final {
    static constexpr std::size_t max_scheduled_voices = 256U;

    struct ScheduledVoice {
        std::uint64_t cue_id = 0;
        std::uint64_t end_ms = 0;
        AudioVoiceHandle handle{};
        bool occupied = false;
    };

    AudioMixer* mixer_ = nullptr;
    const sim_make::AssetCatalog* catalog_ = nullptr;
    DialogueAudioSource* source_ = nullptr;
    sim_make::EngineId engine_ = sim_make::EngineId::Fighting;
    std::array<ScheduledVoice, max_scheduled_voices> scheduled_{};
    std::uint64_t last_time_ms_ = 0;
    bool has_time_ = false;

    ScheduledVoice* find(std::uint64_t cue_id) noexcept
    {
        for (auto& item : scheduled_) {
            if (item.occupied && item.cue_id == cue_id) return &item;
        }
        return nullptr;
    }

    ScheduledVoice* free_slot() noexcept
    {
        for (auto& item : scheduled_) {
            if (!item.occupied) return &item;
        }
        return nullptr;
    }

    void stop_slot(ScheduledVoice& item) noexcept
    {
        if (mixer_ && item.handle.valid()) mixer_->stop(item.handle);
        item = {};
    }

public:
    DialoguePlaybackController(AudioMixer& mixer,
                               const sim_make::AssetCatalog& catalog,
                               sim_make::EngineId engine,
                               DialogueAudioSource& source) noexcept
        : mixer_(&mixer), catalog_(&catalog), source_(&source), engine_(engine)
    {
    }

    DialoguePlaybackController(const DialoguePlaybackController&) = delete;
    DialoguePlaybackController& operator=(const DialoguePlaybackController&) = delete;

    // Call from the timeline/audio control thread. A cue starts once when the
    // playhead enters [start_ms,end_ms); it is stopped when the playhead exits.
    // Seeking backwards clears prior schedule state and permits replay.
    void update(const DialogueTrack& track, std::uint64_t time_ms,
                float gain = 1.0f)
    {
        if (!mixer_ || !catalog_ || !source_) return;

        if (has_time_ && time_ms < last_time_ms_) {
            stop_all();
        }
        last_time_ms_ = time_ms;
        has_time_ = true;

        for (auto& item : scheduled_) {
            if (item.occupied && time_ms >= item.end_ms) stop_slot(item);
        }

        for (const auto& cue : track.cues()) {
            if (time_ms < cue.start_ms || time_ms >= cue.end_ms ||
                cue.voice_asset_id == 0U || find(cue.id)) {
                continue;
            }

            auto* slot = free_slot();
            if (!slot) break;

            const auto* asset = catalog_->find(cue.voice_asset_id);
            if (!asset || asset->engine != engine_ ||
                asset->kind != sim_make::AssetKind::Audio ||
                asset->state != sim_make::AssetState::Imported) {
                continue;
            }

            std::shared_ptr<const VoiceAudioBuffer> audio;
            try {
                audio = source_->load_voice(cue.voice_asset_id);
            } catch (...) {
                continue;
            }
            if (!audio || !audio->valid() ||
                !std::isfinite(gain) || gain < 0.0f || gain > 4.0f) {
                continue;
            }

            const AudioClipView clip{
                audio->samples.data(),
                audio->samples.size() / audio->channels,
                audio->sample_rate,
                audio->channels};
            if (!clip.valid()) continue;

            const auto handle = mixer_->play_owned(
                clip, std::static_pointer_cast<const void>(audio),
                AudioBus::Voice, gain, 0.0f, false);
            if (!handle.valid()) continue;

            *slot = {cue.id, cue.end_ms, handle, true};
        }
    }

    void stop_all() noexcept
    {
        if (mixer_) {
            for (auto& item : scheduled_) {
                if (item.occupied) stop_slot(item);
            }
        } else {
            for (auto& item : scheduled_) item = {};
        }
        has_time_ = false;
        last_time_ms_ = 0;
    }

    std::size_t scheduled_count() const noexcept
    {
        std::size_t count = 0;
        for (const auto& item : scheduled_) {
            if (item.occupied) ++count;
        }
        return count;
    }
};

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

} // namespace mtb::audio
