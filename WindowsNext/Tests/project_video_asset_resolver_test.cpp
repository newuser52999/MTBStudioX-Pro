#include "../Source/Core/project_video_asset_resolver.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

int main()
{
    namespace fs = std::filesystem;
    using namespace mtb::media;
    using namespace mtb::sim_make;

    const auto root = fs::temp_directory_path() /
        ("mtb_video_asset_resolver_" + std::to_string(
            std::chrono::steady_clock::now().time_since_epoch().count()));
    if (!fs::create_directories(root / "Assets" / "Video")) return 1;
    struct Cleanup {
        fs::path path;
        ~Cleanup() { std::error_code error; fs::remove_all(path, error); }
    } cleanup{root};

    const auto video = root / "Assets" / "Video" / "cutscene.mp4";
    {
        std::ofstream out(video, std::ios::binary);
        out << "fixture";
        if (!out) return 2;
    }

    AssetCatalog catalog;
    if (!catalog.add({10U, EngineId::Fighting, AssetKind::Background,
                      "Cutscene", "Assets/Video/cutscene.mp4",
                      "video-hash", AssetState::Imported}) ||
        !catalog.add({11U, EngineId::Platformer, AssetKind::Background,
                      "Other engine", "Assets/Video/cutscene.mp4",
                      "other-hash", AssetState::Imported}) ||
        !catalog.add({12U, EngineId::Fighting, AssetKind::Audio,
                      "Audio", "Assets/Video/cutscene.mp4",
                      "audio-hash", AssetState::Imported}) ||
        !catalog.add({13U, EngineId::Fighting, AssetKind::Background,
                      "Pending", "Assets/Video/missing.mp4",
                      "", AssetState::Pending}) ||
        !catalog.add({14U, EngineId::Fighting, AssetKind::Background,
                      "Unsupported", "Assets/Video/file.mkv",
                      "mkv-hash", AssetState::Imported}) ||
        !catalog.add({15U, EngineId::Fighting, AssetKind::Background,
                      "Traversal", "../outside.mp4",
                      "escape-hash", AssetState::Imported})) return 3;

    ProjectVideoAssetResolver resolver(root, catalog, EngineId::Fighting);
    if (!resolver.ready() || resolver.resolve(10U) != fs::canonical(video))
        return 4;
    if (!resolver.resolve(0U).empty() || !resolver.resolve(999U).empty() ||
        !resolver.resolve(11U).empty() || !resolver.resolve(12U).empty() ||
        !resolver.resolve(13U).empty() || !resolver.resolve(14U).empty() ||
        !resolver.resolve(15U).empty()) return 5;

    ProjectVideoAssetResolver tiny_limit(root, catalog,
                                         EngineId::Fighting, 2U);
    if (tiny_limit.resolve(10U).empty() == false) return 6;

    const auto outside = root.parent_path() /
        (root.filename().string() + "_outside");
    fs::create_directories(outside);
    struct OutsideCleanup {
        fs::path path;
        ~OutsideCleanup() { std::error_code error; fs::remove_all(path, error); }
    } outside_cleanup{outside};
    const auto outside_video = outside / "outside.mp4";
    {
        std::ofstream out(outside_video, std::ios::binary);
        out << "external";
    }
    std::error_code symlink_error;
    fs::create_directory_symlink(outside, root / "Escape", symlink_error);
    if (!symlink_error) {
        if (!catalog.add({16U, EngineId::Fighting, AssetKind::Background,
                          "Symlink escape", "Escape/outside.mp4",
                          "outside-hash", AssetState::Imported})) return 7;
        if (!resolver.resolve(16U).empty()) return 8;
    }

    ProjectVideoAssetResolver missing_root(root / "missing", catalog,
                                            EngineId::Fighting);
    if (!missing_root.resolve(10U).empty()) return 9;

    return 0;
}
