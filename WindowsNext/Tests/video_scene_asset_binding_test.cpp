#include "../Source/Core/video_scene_asset_binding.hpp"

#include <filesystem>
#include <fstream>
#include <string>

int main()
{
    namespace fs = std::filesystem;
    using namespace mtb::media;
    const auto root = fs::temp_directory_path() / "mtb_scene_binding_test";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root / "Media", ec);
    if (ec) return 1;
    { std::ofstream file(root / "Media" / "source.mp4"); file << "fixture"; }

    mtb::sim_make::AssetCatalog assets;
    using mtb::sim_make::AssetRecord;
    using mtb::sim_make::AssetKind;
    using mtb::sim_make::AssetState;
    using mtb::sim_make::EngineId;
    if (!assets.add({1,EngineId::Platformer,AssetKind::Video,"Source",
                     "Media/source.mp4","hash",AssetState::Imported}) ||
        !assets.add({2,EngineId::Platformer,AssetKind::Video,"Missing",
                     "Media/missing.mp4","",AssetState::Imported}) ||
        !assets.add({3,EngineId::Platformer,AssetKind::Video,"Pending",
                     "Media/source.mp4","",AssetState::Pending}) ||
        !assets.add({4,EngineId::Platformer,AssetKind::Background,"Not video",
                     "Media/source.mp4","",AssetState::Imported})) return 2;

    VideoSceneList scenes;
    if (!scenes.add({101,1,0,1000,0,"Valid",""}) ||
        !scenes.add({102,1,900,1500,1000,"Beyond duration",""}) ||
        !scenes.add({103,2,0,500,2000,"Missing file",""}) ||
        !scenes.add({104,3,0,500,3000,"Pending import",""}) ||
        !scenes.add({105,4,0,500,4000,"Wrong asset kind",""})) return 3;

    VideoSourceAssetResolver resolver(root);
    if (!resolver.ready()) return 4;
    const auto report = validate_video_scene_bindings(
        scenes, assets, resolver,
        [](std::uint64_t asset_id, const fs::path&) -> std::uint64_t {
            return asset_id == 1 ? 1200U : 0U;
        });
    if (report.checked != 5 || report.valid != 1 ||
        report.issues.size() != 4) return 5;
    const auto has_issue = [&report](std::uint64_t scene_id,
                                     VideoSceneBindingStatus status) {
        for (const auto& issue : report.issues)
            if (issue.scene_id == scene_id && issue.status == status)
                return true;
        return false;
    };
    if (!has_issue(102,VideoSceneBindingStatus::SceneOutsideSourceDuration) ||
        !has_issue(103,VideoSceneBindingStatus::MissingSource) ||
        !has_issue(104,VideoSceneBindingStatus::AssetNotImported) ||
        !has_issue(105,VideoSceneBindingStatus::InvalidAsset)) return 6;

    // A source whose duration cannot be read is reported, never guessed.
    VideoSceneList one_scene;
    if (!one_scene.add({201,1,0,100,0,"Duration unknown",""})) return 7;
    const auto unknown = validate_video_scene_bindings(
        one_scene, assets, resolver,
        [](std::uint64_t, const fs::path&) -> std::uint64_t { return 0U; });
    if (unknown.valid != 0 || unknown.issues.size() != 1 ||
        unknown.issues[0].status != VideoSceneBindingStatus::MissingDuration)
        return 8;

    // Invalid scene bindings are reported without mutating scene data.
    if (scenes.find(102)->source_end_ms != 1500 ||
        scenes.find(102)->name != "Beyond duration") return 9;

    fs::remove_all(root, ec);
    return 0;
}
