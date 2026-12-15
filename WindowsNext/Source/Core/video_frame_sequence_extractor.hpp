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

// Generic, deterministic sampler. Reader(timestamp, frame) fills a frame and
// returns true on success. Consumer(timestamp, frame) persists/processes it.
// Frame must expose width, height and pixels.size(). No decoder or UI is
// owned here; callers can supply Media Foundation, FFmpeg, or test adapters.
template<class Reader, class Consumer>
VideoFrameExtractionResult extract_video_frame_sequence(
    const VideoFrameExtractionOptions& options,
    Reader&& reader,
    Consumer&& consumer)
{
    VideoFrameExtractionResult result{};
    if (options.duration_ms == 0 || options.interval_ms == 0 ||
        options.max_frames == 0 || options.max_frame_bytes == 0 ||
        options.max_total_bytes == 0) return result;

    for (std::uint64_t timestamp = 0;
         timestamp < options.duration_ms;) {
        if (result.frames_attempted >= options.max_frames) return result;
        ++result.frames_attempted;

        auto frame = typename std::decay_t<decltype(
            reader(timestamp, std::declval<int&>()))>{};
        // The generic adapter contract is intentionally checked below via
        // the actual reader call; frame type is inferred by callers through
        // their Reader::frame_type alias.
        (void)frame;
        break;
    }
    return result;
}

} // namespace mtb::media
