// Clone Mode workspace glue: recovery offer on open, accept/discard, autosave
// held back while an offer is unanswered, workspace capture always valid, and
// a discarded or saved snapshot not coming back from its .bak.

#include "../Source/AppShell/clone_mode_workspace.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>

namespace {
int failures = 0;
void check(bool ok, const char* what)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

using mtb::app::CloneModeWorkspace;
using mtb::media::VideoSceneList;
using ms = std::chrono::milliseconds;

VideoSceneList project_scenes()
{
    VideoSceneList scenes;
    scenes.add({1, 77, 0, 1000, 0, "Opening", ""});
    scenes.add({2, 77, 1000, 2000, 1000, "Dialogue", ""});
    scenes.add({3, 77, 2000, 4000, 2000, "Chase", ""});
    return scenes;
}

std::string text(const VideoSceneList& scenes)
{
    std::ostringstream out;
    mtb::media::save_video_scenes(out, scenes);
    return out.str();
}

std::filesystem::path fresh_root(const char* name)
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / name;
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    return fs::canonical(root);
}
} // namespace

int main()
{
    const auto t0 = CloneModeWorkspace::TimePoint{};

    // 1. Fresh project: nothing to offer; edits autosave after the delay
    //    with the live workspace state.
    const auto root = fresh_root("mtb_clone_mode_workspace_test");
    {
        auto scenes = project_scenes();
        CloneModeWorkspace ws(scenes, root, ms(500));
        check(ws.recovery_ready(), "recovery store ready");
        check(!ws.check_recovery().available, "no offer on a fresh project");
        check(ws.select(2), "select scene 2");
        check(ws.seek_preview(1500), "seek inside scene 2");
        check(!ws.seek_preview(2500), "seek outside scene 2 refused");
        ws.set_scroll_ms(1250.0);
        ws.set_zoom(2.5);
        check(ws.editor().rename_scene(2, "Dialogue revised"), "rename");
        ws.after_edit(t0);
        check(!ws.poll(t0 + ms(499)), "no save before the delay");
        check(ws.needs_project_save(), "edit marks the project unsaved");
        check(ws.poll(t0 + ms(500)), "save after the delay");
        check(!ws.editor().is_dirty(), "editor clean after autosave");
        const auto view = ws.viewport();
        check(view.pixels_per_second == 200.0 &&
              view.horizontal_scroll_ms == 1250.0, "viewport follows zoom/scroll");
    }

    // 2. Reopen with the old project list: offer, autosave held, accept.
    {
        auto scenes = project_scenes();
        CloneModeWorkspace ws(scenes, root, ms(0));
        const auto offer = ws.check_recovery();
        check(offer.available && offer.recovered_scenes == 3 &&
              offer.current_scenes == 3, "offer after a crash");
        check(scenes.find(2)->name == "Dialogue", "offer does not touch the list");
        check(ws.editor().rename_scene(1, "Edited before answering"), "edit");
        ws.after_edit(t0);
        check(!ws.poll(t0 + ms(10)), "autosave held while the offer is open");
        // Held autosave must not have replaced the offered snapshot.
        VideoSceneList on_disk;
        mtb::media::VideoSceneRecoveryStore store(root);
        check(store.restore(on_disk) && on_disk.find(2)->name == "Dialogue revised",
              "snapshot still the crashed session");
        check(ws.accept_recovery(), "accept");
        check(!ws.offer_pending() && !ws.accept_recovery(), "accept only once");
        check(scenes.find(2)->name == "Dialogue revised" &&
              scenes.find(1)->name == "Opening", "recovered list in place");
        check(ws.selected_scene_id() == 2, "selection restored");
        const auto request = ws.preview_request();
        check(request.valid && request.scene_id == 2 &&
              request.source_position_ms == 1500 &&
              request.source_video_asset_id == 77, "preview restored");
        check(ws.scroll_ms() == 1250.0 && ws.zoom() == 2.5, "viewport restored");
        check(!ws.editor().can_undo(), "old history dropped");
        check(!ws.editor().is_dirty(), "not dirty against the snapshot");
        check(ws.needs_project_save(), "project file still needs saving");
        check(ws.project_saved(), "project saved retires the snapshot");
        check(!ws.needs_project_save(), "saved");
        check(!std::filesystem::exists(root / "Recovery" / "video_scenes.autosave") &&
              !std::filesystem::exists(root / "Recovery" / "video_scenes.autosave.bak"),
              "project_saved retires both files");
    }

    // 3. After a save the snapshot is retired: no offer, even from the .bak.
    {
        auto scenes = project_scenes();
        scenes.rename(2, "Dialogue revised");  // what the project now holds
        CloneModeWorkspace ws(scenes, root);
        check(!ws.check_recovery().available, "no offer after project_saved");
    }

    // 4. Discard: list kept, and the .bak does not bring it back next time.
    const auto root2 = fresh_root("mtb_clone_mode_workspace_test_2");
    {
        auto scenes = project_scenes();
        CloneModeWorkspace ws(scenes, root2, ms(0));
        ws.check_recovery();
        ws.editor().delete_scene(3);
        ws.after_edit(t0);
        check(ws.poll(t0), "first snapshot");
        ws.editor().rename_scene(1, "Second");
        ws.after_edit(t0);
        check(ws.poll(t0), "second snapshot (first becomes .bak)");
    }
    {
        // Accidental loss of the primary still allows backup recovery.
        // Explicit retirement is different: remove_snapshot retires both.
        mtb::media::VideoSceneRecoveryStore raw(root2);
        namespace fs = std::filesystem;
        const auto dir = root2 / "Recovery";
        fs::rename(dir / "video_scenes.autosave", dir / "keep");
        VideoSceneList back;
        check(raw.restore(back) && back.scenes().size() == 2 &&
              back.find(1) && back.find(1)->name == "Opening",
              "missing primary restores the earlier backup");
        fs::rename(dir / "keep", dir / "video_scenes.autosave");
    }
    {
        auto scenes = project_scenes();
        CloneModeWorkspace ws(scenes, root2);
        const auto offer = ws.check_recovery();
        check(offer.available && offer.recovered_scenes == 2, "offer to discard");
        check(ws.discard_recovery(), "discard");
        check(scenes.scenes().size() == 3 && scenes.find(1)->name == "Opening",
              "discard keeps the project list");
        check(!ws.discard_recovery(), "discard only once");
        check(!std::filesystem::exists(root2 / "Recovery" / "video_scenes.autosave") &&
              !std::filesystem::exists(root2 / "Recovery" / "video_scenes.autosave.bak"),
              "discard retires both files");
    }
    {
        auto scenes = project_scenes();
        CloneModeWorkspace ws(scenes, root2);
        check(!ws.check_recovery().available, "discarded snapshot stays gone");
    }

    // 5. Capture is always valid: bad zoom/scroll, deleted or trimmed scene.
    {
        auto scenes = project_scenes();
        CloneModeWorkspace ws(scenes, fresh_root("mtb_clone_mode_workspace_test_3"), ms(0));
        ws.set_zoom(std::numeric_limits<double>::quiet_NaN());
        check(ws.zoom() == 1.0, "NaN zoom ignored");
        ws.set_zoom(1000.0);
        check(ws.zoom() == CloneModeWorkspace::max_zoom, "zoom clamped high");
        ws.set_zoom(0.0);
        check(ws.zoom() == CloneModeWorkspace::min_zoom, "zoom clamped low");
        ws.set_scroll_ms(-5.0);
        check(ws.scroll_ms() == 0.0, "negative scroll");
        ws.set_scroll_ms(std::numeric_limits<double>::infinity());
        check(ws.scroll_ms() == 0.0, "infinite scroll");
        ws.set_scroll_ms(1e12);
        check(ws.capture().valid(scenes), "huge scroll clamped valid");

        check(ws.select(3) && ws.seek_preview(3900), "seek late in scene 3");
        check(ws.editor().trim_scene(3, 2000, 3000), "trim scene 3");
        ws.after_edit(t0);
        auto state = ws.capture();
        check(state.valid(scenes) && state.selected_scene_id == 3 &&
              state.preview_position_ms == 2999, "trim clamps the preview");
        check(ws.editor().delete_scene(3), "delete selected scene");
        ws.after_edit(t0);
        state = ws.capture();
        check(state.valid(scenes) && state.selected_scene_id == 0 &&
              state.preview_position_ms == 0, "delete clears the selection");
        check(ws.editor().undo(), "undo delete");
        ws.after_edit(t0);
        state = ws.capture();
        check(state.valid(scenes) && state.selected_scene_id == ws.selected_scene_id(),
              "preview follows editor after undo");
        check(ws.poll(t0), "autosave with sanitised state");
    }

    // 6. Same scenes on disk as in the project: no question, viewport back.
    {
        const auto root4 = fresh_root("mtb_clone_mode_workspace_test_4");
        auto scenes = project_scenes();
        mtb::media::VideoSceneRecoveryStore store(root4);
        mtb::media::VideoSceneWorkspaceState state;
        state.selected_scene_id = 1;
        state.preview_position_ms = 400;
        state.timeline_scroll_ms = 300;
        state.timeline_zoom = 3.0;
        check(store.save(scenes, state), "seed identical snapshot");
        CloneModeWorkspace ws(scenes, root4);
        check(!ws.check_recovery().available, "identical: no offer");
        check(ws.selected_scene_id() == 1 && ws.preview_request().source_position_ms == 400 &&
              ws.zoom() == 3.0 && ws.scroll_ms() == 300.0, "identical: viewport restored");
        check(!ws.needs_project_save(), "identical: nothing to save");
    }

    // A new edit after accepting fallback recovery must not rotate the
    // corrupt primary over the last good backup. Reopen between sessions.
    {
        const auto dir = fresh_root("mtb_clone_mode_workspace_test_5");
        mtb::media::VideoSceneRecoveryStore store(dir);
        const auto damage = [&] {
            std::ofstream out(store.snapshot_path(), std::ios::binary | std::ios::trunc);
            out << "MTBVIDEO_RECOVERY 1\n2 0 1500";
            out.close();
            check(out.good(), "simulate interrupted snapshot");
        };
        {
            auto scenes = project_scenes();
            CloneModeWorkspace ws(scenes, dir, ms(0));
            check(ws.select(2) && ws.seek_preview(1500), "set recovery preview");
            auto next = scenes;
            check(next.rename(2, "Keep this edit") &&
                  ws.editor().replace_scenes(next), "apply detected scenes");
            ws.after_edit(t0);
            check(ws.poll(t0), "save detected scenes");
            check(ws.editor().undo(), "undo replacement");
            ws.after_edit(t0);
            check(ws.poll(t0), "commit second snapshot");
        }
        damage();
        {
            auto scenes = project_scenes();
            CloneModeWorkspace ws(scenes, dir, ms(0));
            check(ws.check_recovery().available && ws.accept_recovery() &&
                  scenes.find(2)->name == "Keep this edit", "accept first fallback");
            check(ws.editor().rename_scene(2, "New edit"), "edit after fallback");
            ws.after_edit(t0);
            check(ws.poll(t0), "commit after recovery");
            VideoSceneList saved;
            check(store.restore(saved) && saved.find(2) &&
                  saved.find(2)->name == "New edit", "new primary is readable");
        }
        damage();
        {
            auto scenes = project_scenes();
            CloneModeWorkspace ws(scenes, dir, ms(0));
            check(ws.check_recovery().available && ws.accept_recovery() &&
                  scenes.find(2)->name == "Keep this edit" &&
                  ws.preview_request().source_position_ms == 1500,
                  "second interruption retains good scenes and preview");
        }
        std::filesystem::remove_all(dir);
    }

    // 7. No usable project root: harmless.
    {
        auto scenes = project_scenes();
        CloneModeWorkspace ws(scenes, "relative/path");
        check(!ws.recovery_ready(), "relative root not ready");
        check(!ws.check_recovery().available, "no offer without a root");
        ws.editor().rename_scene(1, "x");
        ws.after_edit(t0);
        check(!ws.poll(t0 + ms(5000)), "no autosave without a root");
        check(!ws.accept_recovery() && !ws.discard_recovery(), "nothing to answer");
        check(text(scenes).find("x") != std::string::npos, "edit kept");
    }

    std::error_code ec;
    for (const char* n : {"mtb_clone_mode_workspace_test", "mtb_clone_mode_workspace_test_2",
                          "mtb_clone_mode_workspace_test_3", "mtb_clone_mode_workspace_test_4"})
        std::filesystem::remove_all(std::filesystem::temp_directory_path() / n, ec);
    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::puts("clone_mode_workspace_test: all checks passed");
    return 0;
}
