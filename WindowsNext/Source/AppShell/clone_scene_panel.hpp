#pragma once

// What the native window's Video scenes panel does, without windows.h. It
// sits on CloneModeWorkspace (scene editor, preview, autosave, recovery) and
// adds what a panel of text fields and buttons needs:
//
//   * Apply takes a name, source from/to and timeline place typed as text
//     (the Qt panel's m:ss.mmm format) and changes them all or nothing.
//   * One Apply is one Undo. The scene editor records rename, trim and move
//     as separate steps, so the panel remembers how many editor steps each
//     action took and Undo/Redo take back that many at once.
//   * Every change goes through CloneModeWorkspace::after_edit, so the
//     autosave debouncer and the preview selection follow it.
//
// The text the window shows (rows, fields, refusal messages) comes from here
// so the window code only copies strings in and out of controls.

#include "clone_mode_workspace.hpp"
#include "../Editor/clone_scene_model.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace mtb::app {

struct CloneSceneFields {
    std::string name;
    std::string from;   // source start, m:ss.mmm
    std::string to;     // source end
    std::string place;  // timeline start
};

struct CloneSceneRow {
    std::uint64_t id = 0U;
    std::string text;
    bool video_missing = false;  // its source video is not in the project folder
};

// Whether an asset's video file is in the project folder (the window asks
// timeline_mp4_path). Asked at most once per asset for each list shown.
using CloneSceneVideoPresent = std::function<bool(std::uint64_t asset_id)>;

constexpr const char* clone_scene_missing_mark = "   (video missing)";

// Status for a list in which `missing` of `total` scenes have no video, or
// empty when every scene has one.
inline std::string clone_scene_missing_note(std::size_t missing, std::size_t total)
{
    if (missing == 0U) return {};
    if (missing == total && total == 1U)
        return "The scene's video is missing from the project folder. "
               "Import it again, or delete the scene.";
    if (missing == total)
        return "All " + std::to_string(total) +
               " scenes need a video that is missing from the project folder. "
               "Import it again, or delete the scenes.";
    return std::to_string(missing) + " of " + std::to_string(total) +
           (missing == 1U ? " scenes needs" : " scenes need") +
           " a video that is missing from the project folder (marked in the list).";
}

enum class CloneSceneOutcome {
    Changed,
    Unchanged,   // the fields already say what the scene holds
    NoScene,     // nothing selected, or the scene is gone
    BadName,     // empty or over 128 bytes
    BadTime,     // a field is not a time, or past 24 hours
    BadRange,    // from is not before to, or the scene would end past 24 hours
    Refused,     // the scene list would not take it (full, ...)
    NothingToUndo,
    NothingToRedo,
};

inline const char* clone_scene_message(CloneSceneOutcome outcome) noexcept
{
    switch (outcome) {
    case CloneSceneOutcome::Changed: return "Scene changed. Undo takes it back.";
    case CloneSceneOutcome::Unchanged: return "Nothing to change.";
    case CloneSceneOutcome::NoScene: return "Choose a scene first.";
    case CloneSceneOutcome::BadName: return "Not changed: a name needs 1 to 128 characters.";
    case CloneSceneOutcome::BadTime: return "Not changed: write times as m:ss.mmm, at most 24 hours.";
    case CloneSceneOutcome::BadRange: return "Not changed: From must be before To, and the scene must end within 24 hours.";
    case CloneSceneOutcome::Refused: return "Not changed: the scene list refused it.";
    case CloneSceneOutcome::NothingToUndo: return "Nothing to undo.";
    case CloneSceneOutcome::NothingToRedo: return "Nothing to redo.";
    }
    return "";
}

class CloneScenePanel final {
public:
    using TimePoint = CloneModeWorkspace::TimePoint;

private:
    CloneModeWorkspace* workspace_;
    std::uint64_t serial_;
    // Editor steps taken by each panel action, oldest first.
    std::vector<std::size_t> undo_groups_;
    std::vector<std::size_t> redo_groups_;

    mtb::media::VideoSceneTimelineEditor& editor() noexcept
    { return workspace_->editor(); }

    void record(std::size_t steps)
    {
        if (steps == 0U) return;
        undo_groups_.push_back(steps);
        redo_groups_.clear();
        // The editor keeps at most its own history limit; groups it has
        // already forgotten would undo nothing, so drop them from the front.
        std::size_t total = 0U;
        for (auto it = undo_groups_.rbegin(); it != undo_groups_.rend(); ++it) {
            if (total + *it > editor().undo_depth()) {
                undo_groups_.erase(undo_groups_.begin(), it.base());
                break;
            }
            total += *it;
        }
    }

    static std::uint64_t next_serial() noexcept
    {
        static std::atomic<std::uint64_t> counter{0U};
        return ++counter;
    }

public:
    explicit CloneScenePanel(CloneModeWorkspace& workspace) noexcept
        : workspace_(&workspace), serial_(next_serial()) {}

    // Different for every panel made in this process (one per opened
    // project), so work started for one project is not applied to another
    // that happens to reuse its address.
    std::uint64_t serial() const noexcept { return serial_; }

    CloneModeWorkspace& workspace() noexcept { return *workspace_; }
    bool can_undo() const noexcept
    { return !undo_groups_.empty() && workspace_->editor().can_undo(); }
    bool can_redo() const noexcept
    { return !redo_groups_.empty() && workspace_->editor().can_redo(); }

    // The scene list was replaced under the panel (recovery accepted).
    void forget_history() noexcept
    {
        undo_groups_.clear();
        redo_groups_.clear();
    }

    std::vector<CloneSceneRow> rows() const
    {
        std::vector<CloneSceneRow> out;
        for (const auto& scene : workspace_->editor().scenes().scenes())
            out.push_back({scene.id, editor::clone_scenes::row_text(scene), false});
        return out;
    }

    // The rows, with scenes whose source video is gone marked (the file was
    // deleted or moved, or the asset is no longer an imported video). Before,
    // the list looked healthy and each scene had to be selected to find out.
    // A check that throws counts as missing; no check marks nothing.
    std::vector<CloneSceneRow> rows(const CloneSceneVideoPresent& present) const
    {
        auto out = rows();
        if (!present) return out;
        std::vector<std::pair<std::uint64_t, bool>> known;
        const auto& scenes = workspace_->editor().scenes().scenes();
        for (std::size_t i = 0U; i < out.size() && i < scenes.size(); ++i) {
            const auto asset = scenes[i].source_video_asset_id;
            bool here = false, found = false;
            for (const auto& k : known)
                if (k.first == asset) { here = k.second; found = true; break; }
            if (!found) {
                try { here = asset != 0U && present(asset); }
                catch (...) { here = false; }
                known.emplace_back(asset, here);
            }
            if (!here) {
                out[i].video_missing = true;
                out[i].text += clone_scene_missing_mark;
            }
        }
        return out;
    }

    // Fields for a scene, or empty ones when it is not in the list.
    CloneSceneFields fields(std::uint64_t id) const
    {
        const auto* scene = workspace_->editor().scenes().find(id);
        if (!scene) return {};
        return {scene->name,
                editor::clone_scenes::format_ms(scene->source_start_ms),
                editor::clone_scenes::format_ms(scene->source_end_ms),
                editor::clone_scenes::format_ms(scene->timeline_start_ms)};
    }

    bool select(std::uint64_t id) noexcept { return workspace_->select(id); }

    CloneSceneOutcome apply(std::uint64_t id, const CloneSceneFields& fields,
                            TimePoint now)
    {
        const auto* scene = editor().scenes().find(id);
        if (!scene) return CloneSceneOutcome::NoScene;
        if (fields.name.empty() || fields.name.size() > 128U)
            return CloneSceneOutcome::BadName;
        std::uint64_t from = 0U, to = 0U, place = 0U;
        if (!editor::clone_scenes::parse_ms(fields.from, from) ||
            !editor::clone_scenes::parse_ms(fields.to, to) ||
            !editor::clone_scenes::parse_ms(fields.place, place))
            return CloneSceneOutcome::BadTime;
        if (from >= to || place > editor::clone_scenes::max_ms - (to - from))
            return CloneSceneOutcome::BadRange;
        // Check the whole change on a copy first; then the editor's separate
        // steps below cannot fail half way.
        auto trial = editor().scenes();
        if (!editor::clone_scenes::edit_scene(trial, id, fields.name, from, to, place))
            return CloneSceneOutcome::Refused;
        const auto old = *scene;  // the editor replaces the list it points into
        const auto old_length = old.source_end_ms - old.source_start_ms;
        std::size_t steps = 0U;
        bool ok = true;
        if (old.name != fields.name) {
            if (editor().rename_scene(id, fields.name)) ++steps; else ok = false;
        }
        // Trim and move in the order whose middle state is valid: a longer
        // scene moves before it grows, a shorter one shrinks before it moves.
        const bool trim_changes = old.source_start_ms != from || old.source_end_ms != to;
        const bool move_changes = old.timeline_start_ms != place;
        const auto trim = [&] {
            if (!trim_changes || !ok) return;
            if (editor().trim_scene(id, from, to)) ++steps; else ok = false;
        };
        const auto move = [&] {
            if (!move_changes || !ok) return;
            if (editor().move_scene(id, place)) ++steps; else ok = false;
        };
        if (to - from > old_length) { move(); trim(); } else { trim(); move(); }
        if (!ok) {
            // Should not happen after the trial; leave the list as it was.
            for (; steps > 0U; --steps) editor().undo();
            workspace_->after_edit(now);
            return CloneSceneOutcome::Refused;
        }
        if (steps == 0U) return CloneSceneOutcome::Unchanged;
        editor().select(id);
        record(steps);
        workspace_->after_edit(now);
        return CloneSceneOutcome::Changed;
    }

    // A copy right after the original, as the Qt panel makes it. Returns the
    // new scene's id, or 0.
    std::uint64_t duplicate(std::uint64_t id, TimePoint now)
    {
        const auto* scene = editor().scenes().find(id);
        if (!scene) return 0U;
        const auto new_id = editor::clone_scenes::next_scene_id(editor().scenes());
        const auto place = scene->timeline_start_ms +
                           (scene->source_end_ms - scene->source_start_ms);
        if (!editor().duplicate_scene(id, new_id, place)) return 0U;
        const auto* copy = editor().scenes().find(new_id);
        std::size_t steps = 1U;
        if (copy && copy->name.size() <= 123U &&
            editor().rename_scene(new_id, copy->name + " copy")) ++steps;
        record(steps);
        workspace_->after_edit(now);
        return new_id;
    }

    bool remove(std::uint64_t id, TimePoint now)
    {
        if (!editor().delete_scene(id)) return false;
        record(1U);
        workspace_->after_edit(now);
        return true;
    }

    CloneSceneOutcome undo(TimePoint now)
    {
        if (!can_undo()) return CloneSceneOutcome::NothingToUndo;
        const auto steps = undo_groups_.back();
        undo_groups_.pop_back();
        std::size_t done = 0U;
        while (done < steps && editor().undo()) ++done;
        if (done) redo_groups_.push_back(done);
        workspace_->after_edit(now);
        return CloneSceneOutcome::Changed;
    }

    CloneSceneOutcome redo(TimePoint now)
    {
        if (!can_redo()) return CloneSceneOutcome::NothingToRedo;
        const auto steps = redo_groups_.back();
        redo_groups_.pop_back();
        std::size_t done = 0U;
        while (done < steps && editor().redo()) ++done;
        if (done) undo_groups_.push_back(done);
        workspace_->after_edit(now);
        return CloneSceneOutcome::Changed;
    }
};

} // namespace mtb::app
