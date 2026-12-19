#pragma once

#include "video_frame_sequence_extractor.hpp"
#include "video_scene_change_detector.hpp"
#include "rgba_image.hpp"

#include <cstdint>
#include <utility>

namespace mtb::media {

struct VideoSceneAnalysisPipelineResult {
    VideoFrameExtractionResult extraction;
    VideoSceneAnalysisResult analysis;
};

// Samples frames through the existing bounded extractor, runs scene-cut
// detection, and forwards each sampled frame to a caller-owned thumbnail
// consumer. The caller decides where thumbnails and scene metadata are saved.
template<class Reader, class ThumbnailConsumer>
VideoSceneAnalysisPipelineResult analyze_video_scenes(
    const VideoFrameExtractionOptions& extraction_options,
    const VideoSceneAnalysisOptions& analysis_options,
    Reader&& reader,
    ThumbnailConsumer&& thumbnail_consumer)
{
    VideoSceneChangeDetector detector(analysis_options);
    auto extraction = extract_video_frame_sequence<RgbaImage>(
        extraction_options,
        std::forward<Reader>(reader),
        [&detector, &thumbnail_consumer](
            std::uint64_t timestamp_ms, const RgbaImage& frame) {
            if (!detector.add_frame(timestamp_ms, frame)) return false;
            return thumbnail_consumer(timestamp_ms, frame);
        });
    auto analysis = detector.finish();
    if (!extraction.complete) analysis.complete = false;
    return {extraction, std::move(analysis)};
}

} // namespace mtb::media
