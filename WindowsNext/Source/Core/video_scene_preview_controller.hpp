#pragma once

#include "video_scene_list.hpp"

#include <algorithm>
#include <cstdint>

namespace mtb::media {

struct VideoScenePreviewRequest {
    std::uint64_t scene_id = 0U;
    std::uint64_t source_video_asset_id = 0U;
    std::uint64_t source_position_ms = 0U;
    bool valid = false;
};

// Scene-scoped preview transport. It does not own a decoder or mutate the
// saved scene; AppShell forwards the request to its selected video backend.
class VideoScenePreviewController final {
    const VideoSceneList* scenes_ = nullptr;
    std::uint64_t selected_scene_id_ = 0U;
    std::uint64_t source_position_ms_ = 0U;

    const EditableVideoScene* selected() const noexcept
    {
        return scenes_ ? scenes_->find(selected_scene_id_) : nullptr;
    }

    void clamp_to_selected() noexcept
    {
        const auto* scene = selected();
        if (!scene) {
            selected_scene_id_ = 0U;
            source_position_ms_ = 0U;
            return;
        }
        source_position_ms_ = std::max(scene->source_start_ms,
            std::min(source_position_ms_, scene->source_end_ms - 1U));
    }

public:
    explicit VideoScenePreviewController(
        const VideoSceneList& scenes) noexcept : scenes_(&scenes) {}

    std::uint64_t selected_scene_id() const noexcept
    { return selected_scene_id_; }

    std::uint64_t source_position_ms() const noexcept
    { return source_position_ms_; }

    bool select(std::uint64_t scene_id) noexcept
    {
        const auto* scene = scenes_ ? scenes_->find(scene_id) : nullptr;
        if (!scene) return false;
        selected_scene_id_ = scene_id;
        source_position_ms_ = scene->source_start_ms;
        return true;
    }

    bool restore(std::uint64_t scene_id,
                 std::uint64_t source_position_ms) noexcept
    {
        if (!select(scene_id)) return false;
        if (seek_source(source_position_ms)) return true;
        selected_scene_id_ = 0U;
        source_position_ms_ = 0U;
        return false;
    }

    bool seek_source(std::uint64_t source_position_ms) noexcept
    {
        const auto* scene = selected();
        if (!scene || source_position_ms < scene->source_start_ms ||
            source_position_ms >= scene->source_end_ms) return false;
        source_position_ms_ = source_position_ms;
        return true;
    }

    bool seek_fraction(double fraction) noexcept
    {
        const auto* scene = selected();
        if (!scene || !(fraction >= 0.0 && fraction <= 1.0))
            return false;
        const auto duration = scene->source_end_ms - scene->source_start_ms;
        const auto offset = static_cast<std::uint64_t>(
            fraction * static_cast<double>(duration - 1U));
        source_position_ms_ = scene->source_start_ms + offset;
        return true;
    }

    bool next_scene() noexcept
    {
        if (!scenes_) return false;
        const auto& all = scenes_->scenes();
        for (std::size_t i = 0; i < all.size(); ++i) {
            if (all[i].id != selected_scene_id_) continue;
            if (i + 1U >= all.size()) return false;
            return select(all[i + 1U].id);
        }
        return false;
    }

    bool previous_scene() noexcept
    {
        if (!scenes_) return false;
        const auto& all = scenes_->scenes();
        for (std::size_t i = 0; i < all.size(); ++i) {
            if (all[i].id != selected_scene_id_ || i == 0U) continue;
            return select(all[i - 1U].id);
        }
        return false;
    }

    VideoScenePreviewRequest request() noexcept
    {
        clamp_to_selected();
        const auto* scene = selected();
        if (!scene) return {};
        return {scene->id, scene->source_video_asset_id,
                source_position_ms_, true};
    }
};

} // namespace mtb::media
