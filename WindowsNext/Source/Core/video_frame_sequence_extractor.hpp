#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

namespace mtb::media {

struct VideoFrameExtractionOptions {
    std::uint64_t duration_ms = 0;
    std::uint64_t interval_ms = 1000;
    std::uint64_t max_frames = 600;
    std::uint64_t max_frame_bytes = 256ULL * 1024ULL * 1024ULL;
    std::uint64_t max_total_bytes = 2ULL * 1024ULL * 1024ULL * 1024ULL;
};

struct VideoFrameExtractionResult {
    std::uint64_t frames_attempted = 0;
    std::uint64_t frames_emitted = 0;
    std::uint64_t bytes_emitted = 0;
    std::uint64_t last_timestamp_ms = 0;
    bool complete = false;
};

// Frame must expose width, height and pixels.size(). Reader(timestamp, frame)
// decodes a frame; Consumer(timestamp, frame) persists or processes it.
// The extractor owns neither decoder nor output storage and is deterministic.
template<class Frame, class Reader, class Consumer>
VideoFrameExtractionResult extract_video_frame_sequence(
    const VideoFrameExtractionOptions& options,
    Reader&& reader,
    Consumer&& consumer)
{
    VideoFrameExtractionResult result{};
    if (options.duration_ms == 0 || options.interval_ms == 0 ||
        options.max_frames == 0 || options.max_frame_bytes == 0 ||
        options.max_total_bytes == 0) return result;

    for (std::uint64_t timestamp = 0; timestamp < options.duration_ms;) {
        if (result.frames_attempted >= options.max_frames) return result;
        ++result.frames_attempted;

        Frame frame{};
        if (!reader(timestamp, frame)) return result;
        if (frame.width == 0 || frame.height == 0) return result;

        const auto width = static_cast<std::uint64_t>(frame.width);
        const auto height = static_cast<std::uint64_t>(frame.height);
        if (width > std::numeric_limits<std::uint64_t>::max() / height)
            return result;
        const auto pixels = width * height;
        if (pixels > std::numeric_limits<std::uint64_t>::max() / 4ULL)
            return result;
        const auto expected_bytes = pixels * 4ULL;
        const auto actual_bytes =
            static_cast<std::uint64_t>(frame.pixels.size());
        if (expected_bytes != actual_bytes ||
            actual_bytes > options.max_frame_bytes ||
            actual_bytes > options.max_total_bytes - result.bytes_emitted)
            return result;

        if (!consumer(timestamp, frame)) return result;
        ++result.frames_emitted;
        result.bytes_emitted += actual_bytes;
        result.last_timestamp_ms = timestamp;

        if (options.interval_ms >= options.duration_ms - timestamp) {
            result.complete = true;
            return result;
        }
        timestamp += options.interval_ms;
    }
    result.complete = true;
    return result;
}

} // namespace mtb::media
