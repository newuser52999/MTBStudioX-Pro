#pragma once
#include "audio_mixer.hpp"
#include "sim_make_asset_catalog.hpp"
#include "voice_audio_buffer.hpp"
#include <cmath>
#include <cstdint>
#include <memory>
#include <type_traits>
#include <utility>

namespace mtb::audio {
// Plays imported character dialogue/voice assets through the shared mixer.
// Speech synthesis is a separate provider; this bridge handles playback only.
class VoiceLinePlayer {
    AudioMixer* mixer_ = nullptr;
    std::uint64_t asset_id_ = 0;
    AudioClipView clip_{};
    std::shared_ptr<const VoiceAudioBuffer> owned_audio_{};
    float gain_ = 1.0f;

    bool valid_catalog_binding(const sim_make::AssetCatalog& catalog,
                               sim_make::EngineId engine,
                               std::uint64_t asset_id,
                               float gain) const
    {
        const auto* asset = catalog.find(asset_id);
        return asset && asset->engine == engine &&
               asset->kind == sim_make::AssetKind::Audio &&
               asset->state == sim_make::AssetState::Imported &&
               std::isfinite(gain) && gain >= 0.0f && gain <= 4.0f;
    }

public:
    explicit VoiceLinePlayer(AudioMixer* mixer = nullptr) : mixer_(mixer) {}

    void set_mixer(AudioMixer* mixer) { mixer_ = mixer; }
    std::uint64_t asset_id() const { return asset_id_; }
    bool bound() const { return asset_id_ != 0 && clip_.valid(); }

    // Compatibility overload for externally owned decoded PCM. The caller
    // must keep the sample storage alive until playback has finished.
    bool bind(const sim_make::AssetCatalog& catalog, sim_make::EngineId engine,
              std::uint64_t asset_id, AudioClipView clip, float gain = 1.0f)
    {
        if (!valid_catalog_binding(catalog, engine, asset_id, gain) ||
            !clip.valid()) {
            return false;
        }
        asset_id_ = asset_id;
        clip_ = clip;
        owned_audio_.reset();
        gain_ = gain;
        return true;
    }

    // Preferred overload: retain immutable PCM ownership for as long as the
    // player is bound, preventing the mixer from reading a destroyed vector.
    // Constrain a deduced argument so a braced clip cannot also initialize
    // the owning overload (MSVC C2668). Keep C++17 support for WindowsNext.
    // Real shared_ptr<const VoiceAudioBuffer>, mutable shared_ptr and nullptr
    // remain convertible to the owning parameter.
    template <typename Audio,
              std::enable_if_t<std::is_convertible_v<Audio&&,
                  std::shared_ptr<const VoiceAudioBuffer>>, int> = 0>
    bool bind(const sim_make::AssetCatalog& catalog, sim_make::EngineId engine,
              std::uint64_t asset_id, Audio&& audio_in, float gain = 1.0f)
    {
        std::shared_ptr<const VoiceAudioBuffer> audio =
            std::forward<Audio>(audio_in);
        if (!valid_catalog_binding(catalog, engine, asset_id, gain) ||
            !audio || !audio->valid()) {
            return false;
        }

        AudioClipView clip{audio->samples.data(),
                           audio->samples.size() / audio->channels,
                           audio->sample_rate, audio->channels};
        if (!clip.valid()) {
            return false;
        }

        asset_id_ = asset_id;
        clip_ = clip;
        owned_audio_ = std::move(audio);
        gain_ = gain;
        return true;
    }

    AudioVoiceHandle speak(float gain_scale = 1.0f, float pan = 0.0f) const
    {
        if (!mixer_ || !bound() || !std::isfinite(gain_scale) ||
            gain_scale < 0.0f || gain_scale > 4.0f ||
            !std::isfinite(pan) || pan < -1.0f || pan > 1.0f ||
            gain_ * gain_scale > 4.0f) {
            return {};
        }
        if (owned_audio_) {
            return mixer_->play_owned(
                clip_, std::static_pointer_cast<const void>(owned_audio_),
                AudioBus::Voice, gain_ * gain_scale, pan, false);
        }
        return mixer_->play(clip_, AudioBus::Voice, gain_ * gain_scale,
                            pan, false);
    }

    bool stop(AudioVoiceHandle handle)
    {
        return mixer_ && mixer_->stop(handle);
    }

    void clear()
    {
        asset_id_ = 0;
        clip_ = {};
        owned_audio_.reset();
        gain_ = 1.0f;
    }
};
} // namespace mtb::audio
