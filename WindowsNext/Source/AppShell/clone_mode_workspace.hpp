#pragma once

// Clone Mode workspace glue for the application shell. Portable (no
// windows.h): it ties Codex's Core pieces together the way the window will
// use them.
//
//   VideoSceneTimelineEditor     scene edits, undo/redo, dirty tracking
//   VideoScenePreviewController  the scene and source time being previewed
//   VideoSceneAutosaveDebouncer  waits for a quiet moment after an edit
//   VideoSceneRecoveryStore      Recovery/video_scenes.autosave (+ .bak)
//
// On project open the window calls check_recovery(). When the snapshot holds
// a scene list that differs from the one just loaded, the window asks the
// user and calls accept_recovery() or discard_recovery(). Until one of those
// runs, autosave is held back so the snapshot being offered is never
// overwritten by the project that was just opened.
//
// After the project itself is saved the window calls project_saved(), which
// retires the snapshot. VideoSceneRecoveryStore::remove_snapshot() removes
// only the primary file and restore() then falls back to the .bak, which
// would offer an older scene list on the next open. retire_snapshot() writes
// the current list twice first, so both files match the saved project and
// the next check_recovery() finds nothing to offer.

#include "../Core/video_scene_autosave.hpp"
#include "../Core/video_scene_list.hpp"
#include "../Core/video_scene_persistence.hpp"
#include "../Core/video_scene_preview_controller.hpp"
#include "../Core/video_scene_timeline_editor.hpp"
#include "../Core/video_scene_timeline_layout.hpp"

#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <sstream>
#include <string>
#include <utility>

namespace mtb::app {

struct CloneModeRecoveryOffer {
    bool available = false;
    std::size_t recovered_scenes = 0U;
    std::size_t current_scenes = 0U;
};

class CloneModeWorkspace final {
public:
    using Clock = mtb::media::VideoSceneAutosaveDebouncer::Clock;
    using TimePoint = mtb::media::VideoSceneAutosaveDebouncer::TimePoint;

    static constexpr double min_zoom = 0.05;
    static constexpr double max_zoom = 16.0;
    static constexpr double max_scroll_ms = 86400000.0;
    static constexpr double base_pixels_per_second = 80.0;

private:
    mtb::media::VideoSceneList* scenes_;
    mtb::media::VideoSceneTimelineEditor editor_;
    mtb::media::VideoScenePreviewController preview_;
    mtb::media::VideoSceneAutosaveDebouncer debounce_;
    mtb::media::VideoSceneRecoveryStore recovery_;
    double scroll_ms_ = 0.0;
    double zoom_ = 1.0;
    bool offer_pending_ = false;
    bool needs_project_save_ = false;
    mtb::media::VideoSceneList pending_scenes_;
    mtb::media::VideoSceneWorkspaceState pending_state_;

    static std::string encode(const mtb::media::VideoSceneList& scenes)
    {
        std::ostringstream out;
        if (!mtb::media::save_video_scenes(out, scenes)) return {};
        return out.str();
    }

    static double clean_zoom(double zoom) noexcept
    {
        if (!std::isfinite(zoom)) return 1.0;
        return zoom < min_zoom ? min_zoom : (zoom > max_zoom ? max_zoom : zoom);
    }

    static double clean_scroll(double scroll_ms) noexcept
    {
        if (!std::isfinite(scroll_ms) || scroll_ms < 0.0) return 0.0;
        return scroll_ms > max_scroll_ms ? max_scroll_ms : scroll_ms;
    }

    // The editor and the preview each keep a selection; the editor's is the
    // one edits act on, so the preview follows it (undo or delete can drop it).
    void sync_preview_to_editor() noexcept
    {
        const auto id = editor_.selected_scene_id();
        if (id == preview_.selected_scene_id()) return;
        if (id == 0U || !preview_.select(id)) clear_preview();
    }

    void clear_preview() noexcept
    { preview_ = mtb::media::VideoScenePreviewController(*scenes_); }

    void apply(const mtb::media::VideoSceneWorkspaceState& state) noexcept
    {
        scroll_ms_ = clean_scroll(static_cast<double>(state.timeline_scroll_ms));
        zoom_ = clean_zoom(state.timeline_zoom);
        if (state.selected_scene_id != 0U &&
            editor_.select(state.selected_scene_id) &&
            preview_.restore(state.selected_scene_id,
                             state.preview_position_ms)) return;
        // valid() already checked the state; this only guards a list that
        // changed underneath it.
        clear_preview();
        if (editor_.selected_scene_id() != 0U)
            preview_.select(editor_.selected_scene_id());
    }

public:
    CloneModeWorkspace(mtb::media::VideoSceneList& scenes,
                       const std::filesystem::path& project_root,
                       std::chrono::milliseconds autosave_delay =
                           std::chrono::milliseconds(1200))
        : scenes_(&scenes), editor_(scenes), preview_(scenes),
          debounce_(autosave_delay), recovery_(project_root)
    {
        editor_.mark_saved();
    }

    CloneModeWorkspace(const CloneModeWorkspace&) = delete;
    CloneModeWorkspace& operator=(const CloneModeWorkspace&) = delete;

    mtb::media::VideoSceneTimelineEditor& editor() noexcept { return editor_; }
    const mtb::media::VideoSceneTimelineEditor& editor() const noexcept
    { return editor_; }
    bool recovery_ready() const noexcept { return recovery_.ready(); }
    bool offer_pending() const noexcept { return offer_pending_; }
    bool needs_project_save() const noexcept { return needs_project_save_; }
    double scroll_ms() const noexcept { return scroll_ms_; }
    double zoom() const noexcept { return zoom_; }
    std::uint64_t selected_scene_id() const noexcept
    { return editor_.selected_scene() ? editor_.selected_scene_id() : 0U; }

    // ---- Project open -------------------------------------------------
    CloneModeRecoveryOffer check_recovery()
    {
        offer_pending_ = false;
        pending_scenes_.clear();
        pending_state_ = {};
        CloneModeRecoveryOffer offer;
        offer.current_scenes = scenes_->scenes().size();
        if (!recovery_.ready()) return offer;
        mtb::media::VideoSceneList recovered;
        mtb::media::VideoSceneWorkspaceState state;
        if (!recovery_.restore(recovered, &state)) return offer;
        // Same scenes as the project: nothing would be recovered, so do not
        // ask. The saved viewport is still worth having back.
        if (encode(recovered) == encode(*scenes_)) {
            apply(state);
            return offer;
        }
        offer.available = true;
        offer.recovered_scenes = recovered.scenes().size();
        pending_scenes_ = std::move(recovered);
        pending_state_ = state;
        offer_pending_ = true;
        return offer;
    }

    bool accept_recovery()
    {
        if (!offer_pending_) return false;
        *scenes_ = std::move(pending_scenes_);
        pending_scenes_.clear();
        offer_pending_ = false;
        // The old history describes the list that was just replaced.
        editor_.clear_history();
        editor_.mark_saved();  // matches the snapshot already on disk
        debounce_.saved();
        apply(pending_state_);
        pending_state_ = {};
        needs_project_save_ = true;  // the project file is still the old list
        return true;
    }

    bool discard_recovery()
    {
        if (!offer_pending_) return false;
        offer_pending_ = false;
        pending_scenes_.clear();
        pending_state_ = {};
        return retire_snapshot();
    }

    // ---- Replacing the whole list (Find scenes) --------------------------
    // The editor has no undoable whole-list step, so this clears Undo/Redo
    // (the old history describes another list), writes the recovery
    // snapshot at once so a crash keeps the new list, and marks the project
    // unsaved. Refused while a recovery offer is unanswered.
    bool replace_scenes(mtb::media::VideoSceneList next)
    {
        if (offer_pending_) return false;
        const auto keep = editor_.selected_scene_id();
        *scenes_ = std::move(next);
        editor_.clear_history();
        clear_preview();
        // A scene that survived stays selected. Otherwise the editor keeps a
        // stale id until something else is chosen; selected_scene_id() and
        // the snapshot report none.
        if (keep != 0U && editor_.select(keep)) preview_.select(keep);
        needs_project_save_ = true;
        debounce_.saved();
        // Best effort: the list is also in memory, and Save writes it.
        if (recovery_.ready()) recovery_.save(*scenes_, capture());
        return true;
    }

    // ---- Editing --------------------------------------------------------
    bool select(std::uint64_t scene_id) noexcept
    {
        if (!editor_.select(scene_id)) return false;
        sync_preview_to_editor();
        return true;
    }

    bool seek_preview(std::uint64_t source_position_ms) noexcept
    {
        sync_preview_to_editor();
        return preview_.seek_source(source_position_ms);
    }

    void set_scroll_ms(double scroll_ms) noexcept
    { scroll_ms_ = clean_scroll(scroll_ms); }

    void set_zoom(double zoom) noexcept { zoom_ = clean_zoom(zoom); }

    mtb::media::VideoTimelineViewport viewport(
        mtb::media::VideoTimelineViewport base = {}) const noexcept
    {
        base.pixels_per_second = base_pixels_per_second * zoom_;
        base.horizontal_scroll_ms = scroll_ms_;
        return base;
    }

    // Call after every editor mutation (rename, move, trim, undo...).
    void after_edit(TimePoint now) noexcept
    {
        sync_preview_to_editor();
        mtb::media::request_video_scene_autosave(editor_, debounce_, now);
    }

    mtb::media::VideoScenePreviewRequest preview_request() noexcept
    {
        sync_preview_to_editor();
        return preview_.request();
    }

    // Always passes VideoSceneWorkspaceState::valid for the current list.
    mtb::media::VideoSceneWorkspaceState capture() noexcept
    {
        mtb::media::VideoSceneWorkspaceState state;
        state.timeline_scroll_ms =
            static_cast<std::uint64_t>(clean_scroll(scroll_ms_));
        state.timeline_zoom = clean_zoom(zoom_);
        const auto request = preview_request();
        if (request.valid) {
            state.selected_scene_id = request.scene_id;
            state.preview_position_ms = request.source_position_ms;
        }
        return state;
    }

    // Call from the UI loop. Held back while a recovery offer is unanswered.
    bool poll(TimePoint now)
    {
        if (offer_pending_ || !recovery_.ready()) return false;
        if (editor_.is_dirty()) needs_project_save_ = true;
        return mtb::media::poll_video_scene_autosave(
            editor_, debounce_, recovery_, now, capture());
    }

    // ---- Project saved ---------------------------------------------------
    bool project_saved()
    {
        needs_project_save_ = false;
        editor_.mark_saved();
        debounce_.saved();
        if (offer_pending_) return true;  // keep the offer until answered
        return retire_snapshot();
    }

    bool retire_snapshot()
    {
        if (!recovery_.ready()) return false;
        const auto state = capture();
        // Two writes: the primary and the .bak both become the current list.
        if (!recovery_.save(*scenes_, state) ||
            !recovery_.save(*scenes_, state)) return false;
        return recovery_.remove_snapshot();
    }
};

} // namespace mtb::app
