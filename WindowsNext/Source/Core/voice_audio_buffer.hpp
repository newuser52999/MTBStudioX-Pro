#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace mtb::audio {

// Interleaved, normalized floating-point PCM. Build the buffer privately,
// then publish it as shared_ptr<const VoiceAudioBuffer> so playback, dialogue
// and cache consumers share immutable sample storage.
struct VoiceAudioBuffer final {
    static constexpr std::size_t max_samples =
        std::size_t{64U} * 1024U * 1024U;

    std::uint32_t sample_rate = 24'000U;
    std::uint32_t channels = 1U;
    std::vector<float> samples;

    [[nodiscard]] bool valid() const noexcept
    {
        if (sample_rate < 8'000U || sample_rate > 192'000U ||
            (channels != 1U && channels != 2U) ||
            samples.empty() || samples.size() > max_samples ||
            samples.size() % channels != 0U) {
            return false;
        }

        return std::all_of(samples.begin(), samples.end(),
            [](float sample) noexcept {
                return std::isfinite(sample) &&
                       sample >= -1.0f && sample <= 1.0f;
            });
    }

    [[nodiscard]] std::size_t frame_count() const noexcept
    {
        return channels == 0U ? 0U : samples.size() / channels;
    }

    [[nodiscard]] std::size_t byte_size() const noexcept
    {
        if (samples.size() >
            (std::numeric_limits<std::size_t>::max)() / sizeof(float)) {
            return (std::numeric_limits<std::size_t>::max)();
        }
        return samples.size() * sizeof(float);
    }

    [[nodiscard]] double duration_seconds() const noexcept
    {
        if (sample_rate == 0U || channels == 0U ||
            samples.empty() || samples.size() % channels != 0U) {
            return 0.0;
        }

        const auto frames = samples.size() / channels;
        return static_cast<double>(frames) /
               static_cast<double>(sample_rate);
    }
};

} // namespace mtb::audio
