#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace mtb::audio {

// Mutable only while a provider constructs the result. Publish completed audio
// through shared_ptr<const VoiceAudioBuffer> so playback, cache and dialogue
// consumers share a stable lifetime without copying PCM samples.
struct VoiceAudioBuffer final {
    static constexpr std::size_t max_samples = 64U * 1024U * 1024U;

    std::uint32_t sample_rate = 24'000U;
    std::uint16_t channels = 1U;
    std::vector<float> samples{};

    [[nodiscard]] bool valid() const noexcept
    {
        if (sample_rate < 8'000U || sample_rate > 192'000U ||
            (channels != 1U && channels != 2U) ||
            samples.empty() || samples.size() > max_samples ||
            samples.size() % channels != 0U) {
            return false;
        }

        for (const float sample : samples) {
            if (!std::isfinite(sample)) {
                return false;
            }
        }
        return true;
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
        if (!valid()) {
            return 0.0;
        }
        return static_cast<double>(frame_count()) /
            static_cast<double>(sample_rate);
    }
};

} // namespace mtb::audio
