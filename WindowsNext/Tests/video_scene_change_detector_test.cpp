#include "../Source/Core/video_scene_change_detector.hpp"
#include "../Source/Core/video_scene_analysis_pipeline.hpp"

#include <cstdint>
#include <limits>

namespace {
mtb::RgbaImage solid(std::uint8_t r, std::uint8_t g, std::uint8_t b)
{
    mtb::RgbaImage frame;
    frame.width = 8;
    frame.height = 8;
    frame.pixels.reserve(8U * 8U * 4U);
    for (unsigned i = 0; i < 64U; ++i) {
        frame.pixels.push_back(r);
        frame.pixels.push_back(g);
        frame.pixels.push_back(b);
        frame.pixels.push_back(255U);
    }
    return frame;
}
}

int main()
{
    using namespace mtb::media;
    VideoSceneAnalysisOptions options;
    options.histogram_bins_per_channel = 16;
    options.scene_change_threshold = 0.25f;
    options.minimum_scene_duration_ms = 1000;
    options.maximum_frames = 10;

    VideoSceneChangeDetector detector(options);
    const auto dark = solid(0, 0, 0);
    const auto bright = solid(255, 255, 255);
    if (!detector.add_frame(0, dark)) return 1;
    if (!detector.add_frame(500, dark)) return 2;
    if (!detector.add_frame(1000, bright)) return 3;
    auto result = detector.finish();
    if (!result.complete || result.frames_analyzed != 3 ||
        result.boundaries.size() != 1 ||
        result.boundaries[0].timestamp_ms != 1000 ||
        result.boundaries[0].difference < options.scene_change_threshold)
        return 4;

    // A cut cannot be reported before the minimum scene duration.
    detector.reset();
    if (!detector.add_frame(0, dark) ||
        !detector.add_frame(500, bright)) return 5;
    if (!detector.finish().boundaries.empty()) return 6;

    // Gradual small changes within one histogram bin do not produce false cuts.
    detector.reset();
    const auto near_dark = solid(2, 2, 2);
    if (!detector.add_frame(0, dark) ||
        !detector.add_frame(1000, near_dark) ||
        !detector.finish().boundaries.empty()) return 7;

    // Timestamps must increase and malformed RGBA buffers are rejected.
    detector.reset();
    auto malformed = dark;
    malformed.pixels.pop_back();
    if (detector.add_frame(0, malformed) ||
        !detector.add_frame(100, dark) ||
        detector.add_frame(100, bright)) return 8;

    // The configured frame cap prevents unbounded analysis.
    VideoSceneAnalysisOptions limited = options;
    limited.maximum_frames = 1;
    VideoSceneChangeDetector capped(limited);
    if (!capped.add_frame(0, dark) || capped.add_frame(1000, bright) ||
        capped.finish().frames_analyzed != 1) return 9;

    VideoSceneAnalysisOptions invalid = options;
    invalid.histogram_bins_per_channel = 33;
    VideoSceneChangeDetector rejected(invalid);
    if (rejected.add_frame(0, dark) || rejected.finish().complete) return 10;

    VideoFrameExtractionOptions extraction;
    extraction.duration_ms = 2000;
    extraction.interval_ms = 1000;
    extraction.max_frames = 4;
    extraction.max_frame_bytes = 1024;
    extraction.max_total_bytes = 4096;
    std::uint64_t thumbnail_count = 0;
    const auto pipeline = analyze_video_scenes(
        extraction, options,
        [&dark, &bright](std::uint64_t time, mtb::RgbaImage& frame) {
            frame = time == 0 ? dark : bright;
            return true;
        },
        [&thumbnail_count](std::uint64_t, const mtb::RgbaImage&) {
            ++thumbnail_count;
            return true;
        });
    if (!pipeline.extraction.complete ||
        !pipeline.analysis.complete ||
        pipeline.extraction.frames_emitted != 2 ||
        pipeline.analysis.boundaries.size() != 1 ||
        pipeline.analysis.boundaries[0].timestamp_ms != 1000 ||
        thumbnail_count != 2) return 11;

    // The first scene starts at the first accepted source timestamp, not zero.
    // This also covers reset, exact-duration acceptance and later boundaries.
    for (const std::uint64_t start : {5000ULL,
             (std::numeric_limits<unsigned long long>::max)() - 3000ULL}) {
        detector.reset();
        if (detector.add_frame(start - 1, malformed) ||
            !detector.add_frame(start, dark) ||
            !detector.add_frame(start + 999, bright) ||
            !detector.finish().boundaries.empty()) return 12;
        if (!detector.add_frame(start + 1000, dark) ||
            !detector.add_frame(start + 1999, bright) ||
            !detector.add_frame(start + 2000, dark)) return 13;
        const auto shifted = detector.finish();
        if (!shifted.complete || shifted.frames_analyzed != 5 ||
            shifted.boundaries.size() != 2 ||
            shifted.boundaries[0].timestamp_ms != start + 1000 ||
            shifted.boundaries[1].timestamp_ms != start + 2000) return 14;
    }

    // Zero minimum duration still allows the first subsequent cut.
    auto zero = options;
    zero.minimum_scene_duration_ms = 0;
    VideoSceneChangeDetector immediate(zero);
    if (!immediate.add_frame(5000, dark) ||
        !immediate.add_frame(5001, bright) ||
        immediate.finish().boundaries.size() != 1) return 15;

    return 0;
}
