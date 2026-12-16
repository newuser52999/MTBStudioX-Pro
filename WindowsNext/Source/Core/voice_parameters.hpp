#pragma once

#include <cmath>
#include <concepts>
#include <cstdint>

namespace mtb::audio {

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
            pitch_semitones >= minimum_pitch_semitones &&
            pitch_semitones <= maximum_pitch_semitones &&
            std::isfinite(speed) && speed >= minimum_speed &&
            speed <= maximum_speed &&
            std::isfinite(volume) && volume >= minimum_volume &&
            volume <= maximum_volume;
    }

    template<class Capabilities>
    [[nodiscard]] bool supported_by(const Capabilities& capabilities) const noexcept
    {
        return valid() &&
            (pitch_semitones == 0.0f || capabilities.supports_pitch) &&
            (speed == 1.0f || capabilities.supports_speed) &&
            (volume == 1.0f || capabilities.supports_volume);
    }
};

template<typename Capabilities>
concept VoiceParameterCapabilities =
    requires(const Capabilities& capabilities) {
        { capabilities.supports_pitch } -> std::convertible_to<bool>;
        { capabilities.supports_speed } -> std::convertible_to<bool>;
        { capabilities.supports_volume } -> std::convertible_to<bool>;
    };

} // namespace mtb::audio
