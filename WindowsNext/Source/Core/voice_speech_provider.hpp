#pragma once

#include "voice_audio_buffer.hpp"
#include "voice_parameters.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <utility>

// The asynchronous voice pipeline (typed providers, bounded cache, queue) lives
// in mtb::audio::voice_pipeline so its SpeechRequest / SpeechProviderKind do
// not clash with the app's speech_generation_service.hpp, which defines
// different types with the same names in mtb::audio.
namespace mtb::audio::voice_pipeline {

enum class SpeechProviderKind : std::uint8_t {
    LocalCPU,
    LocalGPU,
    LocalNPU,
    OperatingSystem,
    Online
};

[[nodiscard]] constexpr std::string_view
speech_provider_kind_name(
    SpeechProviderKind kind) noexcept
{
    using enum SpeechProviderKind;

    switch (kind) {
        case LocalCPU: return "LocalCPU";
        case LocalGPU: return "LocalGPU";
        case LocalNPU: return "LocalNPU";
        case OperatingSystem:
            return "OperatingSystem";
        case Online: return "Online";
    }

    return "Unknown";
}

[[nodiscard]] constexpr bool is_local_speech_provider_kind(
    SpeechProviderKind kind) noexcept
{
    using enum SpeechProviderKind;
    switch (kind) {
        case LocalCPU:
        case LocalGPU:
        case LocalNPU:
        case OperatingSystem:
            return true;
        case Online:
            return false;
    }
    return false;
}

enum class SpeechError : std::uint8_t {
    None,
    InvalidText,
    InvalidVoice,
    InvalidParameters,
    UnsupportedFeature,
    ProviderUnavailable,
    OnlineNotApproved,
    Cancelled,
    GenerationFailed,
    InvalidAudio,
    AllocationFailed
};

[[nodiscard]] constexpr std::string_view
speech_error_name(SpeechError error) noexcept
{
    using enum SpeechError;

    switch (error) {
        case None: return "None";
        case InvalidText: return "InvalidText";
        case InvalidVoice: return "InvalidVoice";
        case InvalidParameters:
            return "InvalidParameters";
        case UnsupportedFeature:
            return "UnsupportedFeature";
        case ProviderUnavailable:
            return "ProviderUnavailable";
        case OnlineNotApproved:
            return "OnlineNotApproved";
        case Cancelled: return "Cancelled";
        case GenerationFailed:
            return "GenerationFailed";
        case InvalidAudio: return "InvalidAudio";
        case AllocationFailed:
            return "AllocationFailed";
    }

    return "Unknown";
}

struct SpeechCapabilities {
    SpeechProviderKind kind =
        SpeechProviderKind::LocalCPU;

    bool available = false;
    bool supports_pitch = false;
    bool supports_speed = false;
    bool supports_volume = false;
    bool supports_cancellation = false;
    bool supports_progress = false;
    bool supports_multilingual = false;

    std::uint32_t sample_rate = 24'000U;
    std::size_t max_text_bytes = 16'384U;
};

struct SpeechRequest {
    std::string text;
    std::string voice_id;
    std::string language = "en";

    float pitch_semitones = 0.0f;
    float speed = 1.0f;
    float volume = 1.0f;

    bool allow_online = false;
};

struct SpeechResult {
    SpeechError error = SpeechError::None;

    std::shared_ptr<const VoiceAudioBuffer> audio;

    [[nodiscard]] explicit operator bool()
        const noexcept
    {
        return error == SpeechError::None &&
               audio != nullptr;
    }
};

class SpeechGenerationControl final {
public:
    SpeechGenerationControl() = default;

    SpeechGenerationControl(
        const SpeechGenerationControl&) = delete;

    SpeechGenerationControl& operator=(
        const SpeechGenerationControl&) = delete;

    SpeechGenerationControl(
        SpeechGenerationControl&&) = delete;

    SpeechGenerationControl& operator=(
        SpeechGenerationControl&&) = delete;

    void cancel() noexcept {
        cancelled_.store(
            true, std::memory_order_release);
    }

    [[nodiscard]] bool cancelled()
        const noexcept
    {
        return cancelled_.load(
            std::memory_order_acquire);
    }

    void set_progress(float progress) noexcept {
        if (!std::isfinite(progress)) {
            return;
        }

        if (progress <= 0.0f) {
            progress = 0.0f;
        }
        else if (progress > 1.0f) {
            progress = 1.0f;
        }

        progress_.store(
            progress, std::memory_order_relaxed);
    }

    [[nodiscard]] float progress()
        const noexcept
    {
        return progress_.load(
            std::memory_order_relaxed);
    }

    // Call only when no generation is running.
    void reset() noexcept {
        cancelled_.store(
            false, std::memory_order_release);

        progress_.store(
            0.0f, std::memory_order_relaxed);
    }

private:
    std::atomic<bool> cancelled_{false};
    std::atomic<float> progress_{0.0f};
};

template<typename Provider>
concept SpeechGenerationProvider =
    requires(
        Provider& provider,
        const Provider& const_provider,
        const SpeechRequest& request,
        SpeechGenerationControl& control)
{
    {
        const_provider.capabilities()
    } noexcept -> std::same_as<SpeechCapabilities>;

    {
        provider.generate(request, control)
    } -> std::same_as<SpeechResult>;
};

template<SpeechGenerationProvider Provider>
class VoiceSpeechService final {
public:
    static constexpr std::size_t max_text_bytes =
        16'384U;

    static constexpr std::size_t max_voice_id_bytes =
        256U;

    static constexpr std::size_t max_language_bytes =
        32U;

    explicit VoiceSpeechService(
        Provider& provider) noexcept
        : provider_(provider)
    {
    }

    VoiceSpeechService(
        const VoiceSpeechService&) = delete;

    VoiceSpeechService& operator=(
        const VoiceSpeechService&) = delete;

    VoiceSpeechService(
        VoiceSpeechService&&) = delete;

    VoiceSpeechService& operator=(
        VoiceSpeechService&&) = delete;

    [[nodiscard]] const Provider& provider()
        const noexcept
    {
        return provider_;
    }

    [[nodiscard]] SpeechCapabilities capabilities()
        const noexcept
    {
        return provider_.capabilities();
    }

    [[nodiscard]] bool available() const noexcept {
        const auto caps = capabilities();
        return caps.available &&
               (is_local_speech_provider_kind(caps.kind) ||
                caps.kind == SpeechProviderKind::Online);
    }

    [[nodiscard]] bool local() const noexcept {
        return is_local_speech_provider_kind(capabilities().kind);
    }

    [[nodiscard]] SpeechError validate(
        const SpeechRequest& request) const noexcept
    {
        using enum SpeechError;

        const auto caps = capabilities();

        // Unknown capability kinds must not bypass the online approval
        // gate by being implicitly classified as local.
        if (!caps.available ||
            (!is_local_speech_provider_kind(caps.kind) &&
             caps.kind != SpeechProviderKind::Online)) {
            return ProviderUnavailable;
        }

        if (caps.kind == SpeechProviderKind::Online &&
            !request.allow_online) {
            return OnlineNotApproved;
        }

        if (!valid_text(
                request.text, caps.max_text_bytes)) {
            return InvalidText;
        }

        if (!valid_identifier(
                request.voice_id,
                max_voice_id_bytes)) {
            return InvalidVoice;
        }

        if (!valid_identifier(
                request.language,
                max_language_bytes)) {
            return InvalidParameters;
        }

        if (!std::isfinite(request.pitch_semitones) ||
            !std::isfinite(request.speed) ||
            !std::isfinite(request.volume)) {
            return InvalidParameters;
        }

        if (request.pitch_semitones <
                VoiceParameters::minimum_pitch_semitones ||
            request.pitch_semitones >
                VoiceParameters::maximum_pitch_semitones ||
            request.speed <
                VoiceParameters::minimum_speed ||
            request.speed >
                VoiceParameters::maximum_speed ||
            request.volume <
                VoiceParameters::minimum_volume ||
            request.volume >
                VoiceParameters::maximum_volume) {
            return InvalidParameters;
        }

        if (!caps.supports_pitch &&
            request.pitch_semitones != 0.0f) {
            return UnsupportedFeature;
        }

        if (!caps.supports_speed &&
            request.speed != 1.0f) {
            return UnsupportedFeature;
        }

        if (!caps.supports_volume &&
            request.volume != 1.0f) {
            return UnsupportedFeature;
        }

        return None;
    }

    [[nodiscard]] SpeechResult generate(
        const SpeechRequest& request,
        SpeechGenerationControl& control)
    {
        using enum SpeechError;

        if (control.cancelled()) {
            return {Cancelled, nullptr};
        }

        control.set_progress(0.0f);

        const auto validation = validate(request);

        if (validation != None) {
            return {validation, nullptr};
        }

        try {
            auto result =
                provider_.generate(request, control);

            if (control.cancelled()) {
                return {Cancelled, nullptr};
            }

            if (result.error != None) {
                return {result.error, nullptr};
            }

            if (!result.audio ||
                !result.audio->valid()) {
                return {InvalidAudio, nullptr};
            }

            control.set_progress(1.0f);

            return result;
        }
        catch (const std::bad_alloc&) {
            return {AllocationFailed, nullptr};
        }
        catch (...) {
            if (control.cancelled()) {
                return {Cancelled, nullptr};
            }

            return {GenerationFailed, nullptr};
        }
    }

private:
    [[nodiscard]] static bool valid_text(
        std::string_view text,
        std::size_t provider_limit) noexcept
    {
        const auto limit = (std::min)(
            max_text_bytes, provider_limit);

        if (text.empty() || text.size() > limit) {
            return false;
        }

        for (const char ch : text) {
            const auto byte =
                static_cast<unsigned char>(ch);

            if (byte == 127U ||
                (byte < 32U &&
                 ch != '\t' &&
                 ch != '\n' &&
                 ch != '\r')) {
                return false;
            }
        }

        return true;
    }

    [[nodiscard]] static bool valid_identifier(
        std::string_view value,
        std::size_t maximum) noexcept
    {
        if (value.empty() ||
            value.size() > maximum) {
            return false;
        }

        for (const char ch : value) {
            const auto byte =
                static_cast<unsigned char>(ch);

            if (byte < 32U || byte == 127U) {
                return false;
            }
        }

        return true;
    }

    Provider& provider_;
};

} // namespace mtb::audio::voice_pipeline
