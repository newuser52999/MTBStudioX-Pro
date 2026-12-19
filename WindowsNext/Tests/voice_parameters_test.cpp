#include "../Source/Core/voice_parameters.hpp"

#include <limits>

int main()
{
    using mtb::audio::VoiceParameters;

    VoiceParameters parameters;
    if (!parameters.valid()) {
        return 1;
    }

    if (parameters.pitch_semitones != 0.0f ||
        parameters.speed != 1.0f ||
        parameters.volume != 1.0f) {
        return 2;
    }

    parameters.pitch_semitones = -12.0f;
    parameters.speed = 0.5f;
    parameters.volume = 0.0f;
    if (!parameters.valid()) {
        return 3;
    }

    parameters.pitch_semitones = 12.0f;
    parameters.speed = 2.0f;
    parameters.volume = 1.0f;
    if (!parameters.valid()) {
        return 4;
    }

    parameters.pitch_semitones = -12.01f;
    if (parameters.valid() || !parameters.clamp_to_supported_range() ||
        parameters.pitch_semitones != -12.0f || !parameters.valid()) {
        return 5;
    }

    parameters.pitch_semitones = 12.01f;
    parameters.speed = 2.5f;
    parameters.volume = 1.5f;
    if (!parameters.clamp_to_supported_range() ||
        parameters.pitch_semitones != 12.0f ||
        parameters.speed != 2.0f ||
        parameters.volume != 1.0f ||
        !parameters.valid()) {
        return 6;
    }

    parameters.speed = 0.1f;
    parameters.volume = -0.5f;
    if (!parameters.clamp_to_supported_range() ||
        parameters.speed != 0.5f ||
        parameters.volume != 0.0f ||
        !parameters.valid()) {
        return 7;
    }

    parameters.pitch_semitones =
        std::numeric_limits<float>::quiet_NaN();
    if (parameters.valid() || parameters.clamp_to_supported_range()) {
        return 8;
    }

    parameters.reset();
    if (!parameters.valid() ||
        parameters.pitch_semitones != 0.0f ||
        parameters.speed != 1.0f ||
        parameters.volume != 1.0f) {
        return 9;
    }

    parameters.speed = std::numeric_limits<float>::infinity();
    if (parameters.valid() || parameters.clamp_to_supported_range()) {
        return 10;
    }

    parameters.reset();
    parameters.volume = -std::numeric_limits<float>::infinity();
    if (parameters.valid() || parameters.clamp_to_supported_range()) {
        return 11;
    }

    return 0;
}
