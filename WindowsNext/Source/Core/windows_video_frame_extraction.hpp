#pragma once
#ifdef _WIN32

#include "video_frame_sequence_extractor.hpp"
#include "windows_video_reader.hpp"

#include <objbase.h>
#include <mfapi.h>
#include <filesystem>
#include <utility>

namespace mtb::media {

// Convenience adapter for extracting a bounded sequence from one local file.
// Call on a worker thread; COM and Media Foundation lifetimes are scoped here.
template<class Consumer>
VideoFrameExtractionResult extract_windows_video_frames(
    const std::filesystem::path& file,
    VideoFrameExtractionOptions options,
    Consumer&& consumer)
{
    VideoFrameExtractionResult failed{};
    if (file.empty() || !file.is_absolute()) return failed;

    const HRESULT com_result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(com_result)) return failed;
    struct ComLifetime {
        ~ComLifetime() { CoUninitialize(); }
    } com_lifetime;

    if (FAILED(MFStartup(MF_VERSION))) return failed;
    struct MediaFoundationLifetime {
        ~MediaFoundationLifetime() { MFShutdown(); }
    } mf_lifetime;

    WindowsVideoReader reader;
    if (!reader.open(file)) return failed;
    const auto metadata = reader.metadata();
    if (metadata.duration_ms == 0) return failed;

    if (options.duration_ms == 0 ||
        options.duration_ms > metadata.duration_ms) {
        options.duration_ms = metadata.duration_ms;
    }

    return extract_video_frame_sequence<RgbaImage>(
        options,
        [&reader](std::uint64_t timestamp_ms, RgbaImage& frame) {
            return reader.frame_at(timestamp_ms, frame);
        },
        std::forward<Consumer>(consumer));
}

} // namespace mtb::media

#endif
