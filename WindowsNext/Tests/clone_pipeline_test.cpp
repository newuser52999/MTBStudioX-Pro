#include "../Source/Core/clone_pipeline.hpp"
#include <chrono>
#include <filesystem>
#include <string>
#include <fstream>

using namespace mtb::clone;
int main() {
    const auto suffix = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto root = std::filesystem::temp_directory_path() / ("mtb_clone_pipeline_" + suffix);
    std::error_code ec;
    if (!std::filesystem::create_directory(root, ec) || ec) return 1;
    const std::vector<ImportCandidate> candidates{{"models/hero.obj", 4U, true, false}};
    const auto reader = [](const ImportCandidate&, std::vector<std::byte>& out) {
        out = {std::byte{'t'}, std::byte{'e'}, std::byte{'s'}, std::byte{'t'}};
        return true;
    };
    CloneMediaProcessorRegistry providers;
    if (!providers.register_provider(MediaProcessorKind::ThreeDModel,
        [](const MediaProcessRequest&, std::span<const std::byte> input,
           std::vector<std::byte>& output) {
            output.assign(input.begin(), input.end());
            return true;
        })) return 8;
    const auto result = ClonePipeline(CloneFolderLayout(root)).run(candidates, reader, {}, &providers);
    if (!result || result.staged_files != 1U || result.published_files != 1U) return 2;
    const auto output = root / "CloneMode" / "NewClone" / "models" / "hero.obj";
    if (!std::filesystem::is_regular_file(output) ||
        std::filesystem::file_size(output, ec) != 4U || ec) return 3;
    const auto rejected = ClonePipeline(CloneFolderLayout(root)).run(
        {{"../escape.obj", 4U, true, false}}, reader);
    if (rejected.error != PipelineError::ImportRejected) return 4;
    const auto input_root = root / "input";
    std::filesystem::create_directories(input_root / "models", ec);
    if (ec) return 5;
    { std::ofstream out(input_root / "models/from_disk.obj", std::ios::binary); out << "disk"; }
    const auto disk_result = ClonePipeline(CloneFolderLayout(root / "disk_project"))
        .run_from_directory(input_root, {}, &providers);
    if (!disk_result || disk_result.staged_files != 1U ||
        disk_result.published_files != 1U) return 6;
    std::filesystem::remove_all(root, ec);
    return ec ? 5 : 0;
}
