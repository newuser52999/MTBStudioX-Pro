#pragma once

#include "video_scene_list.hpp"
#include "video_source_asset_resolver.hpp"

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

namespace mtb::media {

enum class VideoSceneBindingStatus {
    Valid,
    InvalidAsset,
    AssetNotImported,
    MissingSource,
    InvalidSourcePath,
    MissingDuration,
    SceneOutsideSourceDuration
};

struct VideoSceneBindingIssue {
    std::uint64_t scene_id = 0;
    std::uint64_t asset_id = 0;
    VideoSceneBindingStatus status = VideoSceneBindingStatus::Valid;
};

struct VideoSceneBindingReport {
    std::size_t checked = 0;
    std::size_t valid = 0;
    std::vector<VideoSceneBindingIssue> issues;
    bool complete() const noexcept { return issues.empty(); }
};

// Duration callback returns the decoded source duration in milliseconds.
// Return zero when duration cannot be read. This keeps container/codec
// dependencies outside the scene model and lets the media backend supply it.
template<class DurationProvider>
VideoSceneBindingReport validate_video_scene_bindings(
    const VideoSceneList& scenes,
    const mtb::sim_make::AssetCatalog& assets,
    const VideoSourceAssetResolver& resolver,
    DurationProvider&& duration_provider)
{
    VideoSceneBindingReport report;
    for (const auto& scene : scenes.scenes()) {
        ++report.checked;
        VideoSceneBindingStatus status = VideoSceneBindingStatus::Valid;
        const auto* asset = assets.find(scene.source_video_asset_id);
        if (!asset || asset->kind != mtb::sim_make::AssetKind::Video) {
            status = VideoSceneBindingStatus::InvalidAsset;
        } else if (asset->state != mtb::sim_make::AssetState::Imported) {
            status = VideoSceneBindingStatus::AssetNotImported;
        } else {
            const auto source = resolver.resolve(
                assets, scene.source_video_asset_id);
            if (!source) {
                switch (source.status) {
                case VideoSourceStatus::Missing:
                    status = VideoSceneBindingStatus::MissingSource;
                    break;
                case VideoSourceStatus::InvalidAsset:
                    status = VideoSceneBindingStatus::InvalidAsset;
                    break;
                case VideoSourceStatus::AssetNotImported:
                    status = VideoSceneBindingStatus::AssetNotImported;
                    break;
                default:
                    status = VideoSceneBindingStatus::InvalidSourcePath;
                    break;
                }
            } else {
                const auto duration = duration_provider(
                    scene.source_video_asset_id, source.absolute_path);
                if (duration == 0U) {
                    status = VideoSceneBindingStatus::MissingDuration;
                } else if (scene.source_start_ms >= scene.source_end_ms ||
                           scene.source_end_ms > duration) {
                    status = VideoSceneBindingStatus::SceneOutsideSourceDuration;
                }
            }
        }
        if (status == VideoSceneBindingStatus::Valid) {
            ++report.valid;
        } else {
            report.issues.push_back(
                {scene.id, scene.source_video_asset_id, status});
        }
    }
    return report;
}

} // namespace mtb::media
