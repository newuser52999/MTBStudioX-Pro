#pragma once

#include <algorithm>
#include <cmath>
#ifdef __cpp_concepts
#include <concepts>
#endif

namespace mtb::audio {

// Shared, provider-independent controls for generated speech.
// Provider capability checks remain the responsibility of the speech service.
struct VoiceParameters final {
    static constexpr float minimum_pitch_semitones = -12.0f;
    static constexpr float maximum_pitch_semitones = 12.0f;
    static constexpr float minimum_speed = 0.5f;
    static constexpr float maximum_speed = 2.0f;
    static constexpr float minimum_volume = 0.0f;
    static constexpr float maximum_volume = 1.0f;

    float pitch_semitones = 0.0f;
    float speed = 1.0f;
    float volume = 1.0f;

    [[nodiscard]] bool valid() const noexcept
    {
        return std::isfinite(pitch_semitones) &&
               std::isfinite(speed) &&
               std::isfinite(volume) &&
               pitch_semitones >= minimum_pitch_semitones &&
               pitch_semitones <= maximum_pitch_semitones &&
               speed >= minimum_speed &&
               speed <= maximum_speed &&
               volume >= minimum_volume &&
               volume <= maximum_volume;
    }

    // False when a changed control is one the speech provider cannot apply.
    template <class Capabilities>
    [[nodiscard]] bool supported_by(const Capabilities& capabilities) const noexcept
    {
        return valid() &&
               (pitch_semitones == 0.0f || capabilities.supports_pitch) &&
               (speed == 1.0f || capabilities.supports_speed) &&
               (volume == 1.0f || capabilities.supports_volume);
    }

    // Non-finite values are rejected rather than silently converted.
    [[nodiscard]] bool clamp_to_supported_range() noexcept
    {
        if (!std::isfinite(pitch_semitones) ||
            !std::isfinite(speed) ||
            !std::isfinite(volume)) {
            return false;
        }

        pitch_semitones = (std::clamp)(
            pitch_semitones,
            minimum_pitch_semitones,
            maximum_pitch_semitones);
        speed = (std::clamp)(speed, minimum_speed, maximum_speed);
        volume = (std::clamp)(volume, minimum_volume, maximum_volume);
        return true;
    }

    void reset() noexcept
    {
        pitch_semitones = 0.0f;
        speed = 1.0f;
        volume = 1.0f;
    }
};

#ifdef __cpp_concepts
template <typename Capabilities>
concept VoiceParameterCapabilities =
    requires(const Capabilities& capabilities) {
        { capabilities.supports_pitch } -> std::convertible_to<bool>;
        { capabilities.supports_speed } -> std::convertible_to<bool>;
        { capabilities.supports_volume } -> std::convertible_to<bool>;
    };
#endif

} // namespace mtb::audio
