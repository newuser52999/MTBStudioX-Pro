#include "../Source/Core/clone_ffmpeg_pipeline.hpp"
#include <filesystem>
int main() {
    const auto root = std::filesystem::temp_directory_path() / "mtbstudiox_ffmpeg_pipeline_test";
    mtb::clone::CloneFfmpegPipeline unavailable(root, {});
    if (unavailable.video_provider_available()) return 1;
    if (unavailable.video_provider_registered()) return 2;
    const auto result = unavailable.run_from_directory(root / "missing-source");
    if (result.error != mtb::clone::PipelineError::ImportRejected) return 3;
    return 0;
}