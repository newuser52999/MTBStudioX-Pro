#include "../Source/Core/voice_audio_buffer.hpp"

#include <cmath>
#include <limits>

int main()
{
    using mtb::audio::VoiceAudioBuffer;

    VoiceAudioBuffer audio;
    if (audio.valid() || audio.byte_size() != 0U ||
        audio.duration_seconds() != 0.0) {
        return 1;
    }

    audio.channels = 2U;
    audio.samples = {0.0f, -1.0f, 0.5f, 1.0f};
    if (!audio.valid() || audio.byte_size() != 4U * sizeof(float) ||
        std::abs(audio.duration_seconds() -
                 (2.0 / 24'000.0)) > 1.0e-12) {
        return 2;
    }

    audio.channels = 2U;
    if (!audio.valid() ||
        std::abs(audio.duration_seconds() -
                 (2.0 / 24'000.0)) > 1.0e-12) {
        return 3;
    }

    audio.channels = 1U;
    audio.sample_rate = 7'999U;
    if (audio.valid()) {
        return 4;
    }

    audio.sample_rate = 192'001U;
    if (audio.valid()) {
        return 5;
    }

    audio.sample_rate = 48'000U;
    audio.channels = 3U;
    if (audio.valid()) {
        return 6;
    }

    audio.channels = 2U;
    audio.samples.push_back(0.25f);
    if (audio.valid()) {
        return 7;
    }

    audio.samples = {std::numeric_limits<float>::quiet_NaN()};
    audio.channels = 1U;
    if (audio.valid()) {
        return 8;
    }

    audio.samples = {std::numeric_limits<float>::infinity()};
    if (audio.valid()) {
        return 9;
    }

    audio.samples = {-1.001f};
    if (audio.valid()) {
        return 10;
    }

    audio.samples = {1.001f};
    if (audio.valid()) {
        return 11;
    }

    audio.samples = {0.0f, 0.25f};
    audio.sample_rate = 8'000U;
    audio.channels = 1U;
    if (!audio.valid() || audio.duration_seconds() != 2.0 / 8'000.0) {
        return 12;
    }

    audio.samples.clear();
    if (audio.valid() || audio.duration_seconds() != 0.0) {
        return 13;
    }

    return 0;
}
