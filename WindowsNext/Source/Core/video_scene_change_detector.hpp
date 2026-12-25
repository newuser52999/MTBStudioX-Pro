#pragma once

#include "rgba_image.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

namespace mtb::media {

struct VideoSceneBoundary {
    std::uint64_t timestamp_ms = 0;
    float difference = 0.0f;
};

struct VideoSceneAnalysisOptions {
    std::uint32_t histogram_bins_per_channel = 16;
    float scene_change_threshold = 0.28f;
    std::uint64_t minimum_scene_duration_ms = 500;
    std::uint64_t maximum_frames = 10000;
};

struct VideoSceneAnalysisResult {
    std::vector<VideoSceneBoundary> boundaries;
    std::uint64_t frames_analyzed = 0;
    bool complete = false;
};

class VideoSceneChangeDetector final {
    using Histogram = std::array<std::uint64_t, 3U * 32U>;
    VideoSceneAnalysisOptions options_;
    Histogram previous_{};
    bool has_previous_ = false;
    std::uint64_t previous_timestamp_ms_ = 0;
    std::uint64_t last_boundary_ms_ = 0;
    VideoSceneAnalysisResult result_;

    bool valid_frame(const RgbaImage& frame) const noexcept
    {
        if (!frame.width || !frame.height || frame.width > 16384U ||
            frame.height > 16384U) return false;
        const auto pixels = static_cast<std::uint64_t>(frame.width) *
                            static_cast<std::uint64_t>(frame.height);
        return pixels <= (std::numeric_limits<std::size_t>::max)() / 4U &&
               frame.pixels.size() == static_cast<std::size_t>(pixels * 4U);
    }

    Histogram histogram(const RgbaImage& frame) const noexcept
    {
        Histogram bins{};
        const auto count = static_cast<std::size_t>(frame.width) *
                           frame.height;
        const auto channel_bins = options_.histogram_bins_per_channel;
        const auto step = std::max<std::size_t>(1U, count / 65536U);
        for (std::size_t pixel = 0; pixel < count; pixel += step) {
            const auto offset = pixel * 4U;
            for (std::size_t channel = 0; channel < 3U; ++channel) {
                const auto value = frame.pixels[offset + channel];
                const auto bin = static_cast<std::size_t>(
                    value * channel_bins / 256U);
                ++bins[channel * 32U + bin];
            }
        }
        return bins;
    }

    float distance(const Histogram& a, const Histogram& b) const noexcept
    {
        double total = 0.0;
        const auto bins = options_.histogram_bins_per_channel;
        for (std::size_t channel = 0; channel < 3U; ++channel) {
            std::uint64_t sum_a = 0, sum_b = 0;
            for (std::size_t bin = 0; bin < bins; ++bin) {
                sum_a += a[channel * 32U + bin];
                sum_b += b[channel * 32U + bin];
            }
            if (!sum_a || !sum_b) return 1.0f;
            // Each channel counts at most 16384 x 16384 pixels, exactly
            // representable in double even without histogram subsampling.
            const double count_a = static_cast<double>(sum_a);
            const double count_b = static_cast<double>(sum_b);
            for (std::size_t bin = 0; bin < bins; ++bin) {
                const auto av = static_cast<double>(
                    a[channel * 32U + bin]) / count_a;
                const auto bv = static_cast<double>(
                    b[channel * 32U + bin]) / count_b;
                total += std::abs(av - bv);
            }
        }
        return static_cast<float>(total / 6.0);
    }

public:
    explicit VideoSceneChangeDetector(
        VideoSceneAnalysisOptions options = {}) : options_(options)
    {
        if (options_.histogram_bins_per_channel == 0U ||
            options_.histogram_bins_per_channel > 32U ||
            !std::isfinite(options_.scene_change_threshold) ||
            options_.scene_change_threshold <= 0.0f ||
            options_.scene_change_threshold > 1.0f ||
            options_.maximum_frames == 0U) {
            options_.maximum_frames = 0U;
        }
    }

    bool add_frame(std::uint64_t timestamp_ms, const RgbaImage& frame)
    {
        if (options_.maximum_frames == 0U ||
            result_.frames_analyzed >= options_.maximum_frames ||
            !valid_frame(frame) ||
            (has_previous_ && timestamp_ms <= previous_timestamp_ms_)) {
            return false;
        }

        const auto current = histogram(frame);
        if (has_previous_) {
            const auto change = distance(previous_, current);
            if (change >= options_.scene_change_threshold &&
                timestamp_ms - last_boundary_ms_ >=
                    options_.minimum_scene_duration_ms) {
                result_.boundaries.push_back({timestamp_ms, change});
                last_boundary_ms_ = timestamp_ms;
            }
        }

        previous_ = current;
        previous_timestamp_ms_ = timestamp_ms;
        has_previous_ = true;
        ++result_.frames_analyzed;
        return true;
    }

    VideoSceneAnalysisResult finish()
    {
        result_.complete = has_previous_;
        return result_;
    }

    void reset() noexcept
    {
        previous_ = {};
        has_previous_ = false;
        previous_timestamp_ms_ = 0;
        last_boundary_ms_ = 0;
        result_ = {};
    }
};

} // namespace mtb::media
