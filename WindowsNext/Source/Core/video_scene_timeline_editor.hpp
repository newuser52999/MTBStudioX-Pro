#pragma once

#include "video_scene_list.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace mtb::media {

// Editing model for the Clone Mode scene timeline. The GUI owns this adapter
// for the lifetime of its project view; scene data remains in VideoSceneList
// and therefore uses the existing project serializer.
class VideoSceneTimelineEditor final {
    static constexpr std::size_t history_limit = 100U;
    VideoSceneList* scenes_ = nullptr;
    std::uint64_t selected_scene_id_ = 0U;
    std::vector<VideoSceneList> undo_;
    std::vector<VideoSceneList> redo_;
    std::uint64_t revision_ = 0U;
    std::uint64_t saved_revision_ = 0U;

    void remember()
    {
        undo_.push_back(*scenes_);
        if (undo_.size() > history_limit) undo_.erase(undo_.begin());
        redo_.clear();
        ++revision_;
    }

    void repair_selection()
    {
        if (selected_scene_id_ && !scenes_->find(selected_scene_id_))
            selected_scene_id_ = 0U;
    }

public:
    explicit VideoSceneTimelineEditor(VideoSceneList& scenes) noexcept
        : scenes_(&scenes) {}

    const VideoSceneList& scenes() const noexcept { return *scenes_; }
    std::uint64_t selected_scene_id() const noexcept
    { return selected_scene_id_; }
    const EditableVideoScene* selected_scene() const noexcept
    { return scenes_->find(selected_scene_id_); }
    bool can_undo() const noexcept { return !undo_.empty(); }
    bool can_redo() const noexcept { return !redo_.empty(); }
    std::size_t undo_depth() const noexcept { return undo_.size(); }
    std::uint64_t revision() const noexcept { return revision_; }
    bool is_dirty() const noexcept { return revision_ != saved_revision_; }
    void mark_saved() noexcept { saved_revision_ = revision_; }

    bool select(std::uint64_t id) noexcept
    {
        if (!scenes_->find(id)) return false;
        selected_scene_id_ = id;
        return true;
    }

    bool rename_scene(std::uint64_t id, const std::string& name)
    {
        const auto* before = scenes_->find(id);
        if (!before || before->name == name) return false;
        VideoSceneList candidate = *scenes_;
        if (!candidate.rename(id, name)) return false;
        remember();
        *scenes_ = std::move(candidate);
        return true;
    }

    bool set_scene_thumbnail(std::uint64_t id,
                             const std::string& relative_path)
    {
        const auto* before = scenes_->find(id);
        if (!before || before->thumbnail_relative_path == relative_path)
            return false;
        VideoSceneList candidate = *scenes_;
        if (!candidate.set_thumbnail(id, relative_path)) return false;
        remember();
        *scenes_ = std::move(candidate);
        return true;
    }

    bool clear_scene_thumbnail(std::uint64_t id)
    {
        const auto* before = scenes_->find(id);
        if (!before || before->thumbnail_relative_path.empty()) return false;
        VideoSceneList candidate = *scenes_;
        if (!candidate.clear_thumbnail(id)) return false;
        remember();
        *scenes_ = std::move(candidate);
        return true;
    }

    bool move_scene(std::uint64_t id, std::uint64_t timeline_start_ms)
    {
        const auto* before = scenes_->find(id);
        if (!before || before->timeline_start_ms == timeline_start_ms)
            return false;
        VideoSceneList candidate = *scenes_;
        if (!candidate.move(id, timeline_start_ms)) return false;
        remember();
        *scenes_ = std::move(candidate);
        return true;
    }

    bool trim_scene(std::uint64_t id, std::uint64_t source_start_ms,
                    std::uint64_t source_end_ms)
    {
        const auto* before = scenes_->find(id);
        if (!before || (before->source_start_ms == source_start_ms &&
                        before->source_end_ms == source_end_ms)) return false;
        VideoSceneList candidate = *scenes_;
        if (!candidate.trim_source(id, source_start_ms, source_end_ms))
            return false;
        remember();
        *scenes_ = std::move(candidate);
        return true;
    }

    bool duplicate_scene(std::uint64_t source_id, std::uint64_t new_id,
                         std::uint64_t timeline_start_ms)
    {
        VideoSceneList candidate = *scenes_;
        if (!candidate.duplicate(source_id, new_id, timeline_start_ms))
            return false;
        remember();
        *scenes_ = std::move(candidate);
        selected_scene_id_ = new_id;
        return true;
    }

    bool delete_scene(std::uint64_t id)
    {
        VideoSceneList candidate = *scenes_;
        if (!candidate.remove(id)) return false;
        remember();
        *scenes_ = std::move(candidate);
        repair_selection();
        return true;
    }

    // Commit a validated whole-list candidate (for example, Find scenes)
    // as one edit. A no-op must not clear redo or schedule a new autosave.
    bool replace_scenes(VideoSceneList candidate)
    {
        const auto& before = scenes_->scenes();
        const auto& after = candidate.scenes();
        bool same = before.size() == after.size();
        for (std::size_t i = 0; same && i < before.size(); ++i) {
            const auto& a = before[i];
            const auto& b = after[i];
            same = a.id == b.id &&
                a.source_video_asset_id == b.source_video_asset_id &&
                a.source_start_ms == b.source_start_ms &&
                a.source_end_ms == b.source_end_ms &&
                a.timeline_start_ms == b.timeline_start_ms &&
                a.name == b.name &&
                a.thumbnail_relative_path == b.thumbnail_relative_path;
        }
        if (same) return false;
        remember();
        *scenes_ = std::move(candidate);
        repair_selection();
        return true;
    }

    bool undo()
    {
        if (undo_.empty()) return false;
        redo_.push_back(*scenes_);
        *scenes_ = std::move(undo_.back());
        undo_.pop_back();
        ++revision_;
        repair_selection();
        return true;
    }

    bool redo()
    {
        if (redo_.empty()) return false;
        undo_.push_back(*scenes_);
        if (undo_.size() > history_limit) undo_.erase(undo_.begin());
        *scenes_ = std::move(redo_.back());
        redo_.pop_back();
        ++revision_;
        repair_selection();
        return true;
    }

    void clear_history() noexcept
    {
        undo_.clear();
        redo_.clear();
    }
};

} // namespace mtb::media
