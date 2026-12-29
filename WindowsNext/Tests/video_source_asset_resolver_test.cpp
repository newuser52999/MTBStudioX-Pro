#include "../Source/Core/video_source_asset_resolver.hpp"

#include <filesystem>
#include <fstream>
#include <string>

int main()
{
    namespace fs = std::filesystem;
    using namespace mtb::media;
    const auto root = fs::temp_directory_path() /
        ("mtb_video_resolver_" + std::to_string(
            static_cast<unsigned long long>(
                std::hash<std::string>{}("MTBStudioX-Pro"))));
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "Media", ec);
    if (ec) return 1;
    fs::create_directories(root / "Relocated", ec);
    if (ec) return 2;

    const auto original = root / "Media" / "source.mp4";
    const auto relocated = root / "Relocated" / "source.mp4";
    { std::ofstream file(original, std::ios::binary); file << "video"; }
    { std::ofstream file(relocated, std::ios::binary); file << "video"; }
    if (!fs::exists(original) || !fs::exists(relocated)) return 3;

    mtb::sim_make::AssetCatalog assets;
    mtb::sim_make::AssetRecord video;
    video.id = 700;
    video.engine = mtb::sim_make::EngineId::Platformer;
    video.kind = mtb::sim_make::AssetKind::Video;
    video.logical_name = "Source footage";
    video.relative_source = "Media/source.mp4";
    video.content_hash = "sha256:preserve-this";
    video.state = mtb::sim_make::AssetState::Imported;
    if (!assets.add(video)) return 4;

    mtb::sim_make::AssetRecord image = video;
    image.id = 701;
    image.kind = mtb::sim_make::AssetKind::Background;
    image.logical_name = "Background";
    image.relative_source = "Media/source.mp4";
    if (!assets.add(image)) return 5;

    VideoSourceAssetResolver resolver(root);
    if (!resolver.ready()) return 6;
    const auto found = resolver.resolve(assets, 700);
    if (!found || found.relative_path != "Media/source.mp4" ||
        found.absolute_path != fs::canonical(original)) return 7;
    if (resolver.resolve(assets, 999).status !=
            VideoSourceStatus::InvalidAsset ||
        resolver.resolve(assets, 701).status !=
            VideoSourceStatus::InvalidAsset) return 8;

    // Missing media is reported without changing the stored source path.
    if (!fs::remove(original)) return 9;
    const auto missing = resolver.resolve(assets, 700);
    if (missing.status != VideoSourceStatus::Missing ||
        assets.find(700)->relative_source != "Media/source.mp4") return 10;

    // Reconnection changes only the relative path; identity and hash survive.
    if (!resolver.reconnect(assets, 700, relocated)) return 11;
    const auto recovered = resolver.resolve(assets, 700);
    if (!recovered || recovered.relative_path != "Relocated/source.mp4" ||
        assets.find(700)->id != 700 ||
        assets.find(700)->content_hash != "sha256:preserve-this" ||
        assets.find(700)->logical_name != "Source footage") return 12;

    if (resolver.reconnect(assets, 701, relocated) ||
        resolver.reconnect(assets, 700, root / "not-found.mp4") ||
        resolver.reconnect(assets, 700, fs::temp_directory_path())) return 13;

    // Traversal and absolute paths are rejected by the catalog/path boundary.
    if (assets.rename(700, "Source footage", "../outside.mp4")) return 14;

    // A symlink that escapes the project root must never resolve.
    const auto outside = fs::temp_directory_path() / "mtb_video_outside.mp4";
    { std::ofstream file(outside, std::ios::binary); file << "outside"; }
    std::error_code symlink_error;
    fs::create_symlink(outside, root / "Media" / "escape.mp4", symlink_error);
    if (!symlink_error) {
        if (!assets.rename(700, "Source footage", "Media/escape.mp4"))
            return 15;
        if (resolver.resolve(assets, 700).status !=
            VideoSourceStatus::OutsideProject) return 16;
    }

    // Catalog strings must stay UTF-8 even with C++20/26 char8_t paths.
    const std::string clip = "Media/caf\xC3\xA9.mp4";
    const auto path = root / mtb::utf8_path(clip);
    { std::ofstream file(path, std::ios::binary); file << "video"; }
    if (!assets.rename(700, "Source footage", clip)) return 17;
    const auto imported = resolver.resolve(assets, 700);
    if (!imported || imported.relative_path != clip ||
        imported.absolute_path != fs::canonical(path)) return 18;

    fs::remove_all(root, ec);
    fs::remove(outside, ec);
    return 0;
}
