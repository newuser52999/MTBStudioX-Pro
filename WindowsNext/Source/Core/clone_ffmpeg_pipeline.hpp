#pragma once
#include "clone_ffmpeg_video_provider.hpp"
#include "clone_pipeline.hpp"
#include <filesystem>
#include <utility>

namespace mtb::clone {
// Application-facing owner for the FFmpeg provider, registry and pipeline.
// The provider is explicitly opt-in; unavailable FFmpeg never degrades to a
// pass-through processor. The callback stored in the registry owns its config.
class CloneFfmpegPipeline final {
public:
    CloneFfmpegPipeline(std::filesystem::path project_root,
                        std::filesystem::path ffmpeg_executable)
        : layout_(std::move(project_root)),
          provider_(std::move(ffmpeg_executable)),
          pipeline_(layout_) {
        provider_registered_ = provider_.register_with(processors_);
    }

    [[nodiscard]] bool video_provider_available() const noexcept {
        return provider_.available();
    }

    [[nodiscard]] bool video_provider_registered() const noexcept {
        return provider_registered_ && processors_.has_provider(MediaProcessorKind::Video);
    }

    [[nodiscard]] PipelineResult run_from_directory(
        const std::filesystem::path& authorised_source_root,
        const ImportPolicy& policy = {}) const {
        return pipeline_.run_from_directory(authorised_source_root, policy, &processors_);
    }

private:
    CloneFolderLayout layout_;
    FfmpegVideoProvider provider_;
    CloneMediaProcessorRegistry processors_;
    ClonePipeline pipeline_;
    bool provider_registered_ = false;
};
} // namespace mtb::clone
