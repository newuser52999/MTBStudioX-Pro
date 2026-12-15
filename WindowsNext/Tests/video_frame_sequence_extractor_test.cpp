#include "../Source/Core/video_frame_sequence_extractor.hpp"

#include <cstdint>
#include <vector>

struct Frame {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> pixels;
};

int main()
{
    using namespace mtb::media;
    VideoFrameExtractionOptions options;
    options.duration_ms = 2500;
    options.interval_ms = 1000;
    options.max_frames = 8;
    options.max_frame_bytes = 64;
    options.max_total_bytes = 128;

    std::vector<std::uint64_t> timestamps;
    const auto read = [](std::uint64_t timestamp, Frame& frame) {
        frame.width = 2;
        frame.height = 2;
        frame.pixels.assign(16, static_cast<std::uint8_t>(timestamp / 1000));
        return true;
    };
    const auto write = [&timestamps](std::uint64_t timestamp,
                                     const Frame& frame) {
        if (frame.pixels.size() != 16) return false;
        timestamps.push_back(timestamp);
        return true;
    };

    const auto complete =
        extract_video_frame_sequence<Frame>(options, read, write);
    if (!complete.complete || complete.frames_attempted != 3 ||
        complete.frames_emitted != 3 || complete.bytes_emitted != 48 ||
        complete.last_timestamp_ms != 2000 ||
        timestamps != std::vector<std::uint64_t>{0, 1000, 2000}) return 1;

    auto capped = options;
    capped.max_frames = 2;
    timestamps.clear();
    const auto frame_limited =
        extract_video_frame_sequence<Frame>(capped, read, write);
    if (frame_limited.complete || frame_limited.frames_emitted != 2 ||
        timestamps.size() != 2) return 2;

    auto byte_limited = options;
    byte_limited.max_total_bytes = 31;
    timestamps.clear();
    const auto byte_result =
        extract_video_frame_sequence<Frame>(byte_limited, read, write);
    if (byte_result.complete || byte_result.frames_emitted != 1 ||
        byte_result.bytes_emitted != 16) return 3;

    auto frame_limited_bytes = options;
    frame_limited_bytes.max_frame_bytes = 15;
    const auto oversized =
        extract_video_frame_sequence<Frame>(
            frame_limited_bytes, read, write);
    if (oversized.complete || oversized.frames_emitted != 0) return 4;

    const auto decode_failure = [](std::uint64_t, Frame&) { return false; };
    const auto failed_decode =
        extract_video_frame_sequence<Frame>(options, decode_failure, write);
    if (failed_decode.complete || failed_decode.frames_attempted != 1 ||
        failed_decode.frames_emitted != 0) return 5;

    const auto bad_frame = [](std::uint64_t, Frame& frame) {
        frame.width = 2;
        frame.height = 2;
        frame.pixels.assign(15, 0);
        return true;
    };
    const auto invalid_pixels =
        extract_video_frame_sequence<Frame>(options, bad_frame, write);
    if (invalid_pixels.complete || invalid_pixels.frames_emitted != 0)
        return 6;

    const auto reject_output = [](std::uint64_t, const Frame&) {
        return false;
    };
    const auto failed_write =
        extract_video_frame_sequence<Frame>(options, read, reject_output);
    if (failed_write.complete || failed_write.frames_emitted != 0 ||
        failed_write.bytes_emitted != 0) return 7;

    auto invalid_options = options;
    invalid_options.interval_ms = 0;
    const auto invalid =
        extract_video_frame_sequence<Frame>(invalid_options, read, write);
    if (invalid.complete || invalid.frames_attempted != 0) return 8;

    return 0;
}
