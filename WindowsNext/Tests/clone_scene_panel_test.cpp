// The native window's Video scenes panel logic: fields as text, Apply all or
// nothing, one Undo per panel action, trim/move order near the 24 hour end,
// duplicate and delete, the editor's history limit, random edits against the
// Qt panel's edit_scene, and autosave/recovery through the workspace.

#include "../Source/AppShell/clone_scene_panel.hpp"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <random>
#include <sstream>
#include <string>
#include <vector>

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
using mtb::app::CloneSceneFields;
using mtb::app::CloneSceneOutcome;
using mtb::app::CloneScenePanel;
using mtb::media::VideoSceneList;
using ms = std::chrono::milliseconds;
namespace cs = mtb::editor::clone_scenes;
constexpr std::uint64_t day = cs::max_ms;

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

// Builds a refusal case and checks it changed nothing.
void refused(CloneScenePanel& panel, VideoSceneList& scenes, std::uint64_t id,
             const CloneSceneFields& f, CloneSceneOutcome want, const char* what)
{
    const auto before = text(scenes);
    const auto depth = panel.workspace().editor().undo_depth();
    const auto got = panel.apply(id, f, {});
    check(got == want, what);
    check(text(scenes) == before && panel.workspace().editor().undo_depth() == depth,
          "a refused Apply changes nothing");
}
} // namespace

int main()
{
    const auto t0 = CloneModeWorkspace::TimePoint{};

    // 1. Rows and fields as the window shows them.
    {
        auto scenes = project_scenes();
        CloneModeWorkspace ws(scenes, {});
        CloneScenePanel panel(ws);
        const auto rows = panel.rows();
        check(rows.size() == 3 && rows[0].id == 1 && rows[2].id == 3, "rows in timeline order");
        check(rows[1].text == "Dialogue   0:01.000 to 0:02.000 (1.0 s) at 0:01.000", "row text");
        const auto f = panel.fields(3);
        check(f.name == "Chase" && f.from == "0:02.000" && f.to == "0:04.000" &&
              f.place == "0:02.000", "fields of a scene");
        check(panel.fields(99).name.empty(), "no fields for a missing scene");
        check(!panel.can_undo() && !panel.can_redo(), "nothing to undo at first");
        check(panel.undo(t0) == CloneSceneOutcome::NothingToUndo, "undo with no history");
        check(panel.redo(t0) == CloneSceneOutcome::NothingToRedo, "redo with no history");
    }

    // 2. Apply changes name, range and place together; one Undo takes it all back.
    {
        auto scenes = project_scenes();
        CloneModeWorkspace ws(scenes, {});
        CloneScenePanel panel(ws);
        const auto original = text(scenes);
        check(panel.apply(2, {"Talk", "0:01.250", "0:03", "5.5"}, t0) ==
                  CloneSceneOutcome::Changed, "apply all fields");
        const auto* s = scenes.find(2);
        check(s && s->name == "Talk" && s->source_start_ms == 1250 &&
              s->source_end_ms == 3000 && s->timeline_start_ms == 5500, "all fields applied");
        check(ws.editor().undo_depth() == 3 && panel.can_undo(), "three editor steps");
        check(ws.selected_scene_id() == 2, "edited scene selected");
        check(panel.rows().back().id == 2, "moved scene goes to its new place in the list");
        const auto edited = text(scenes);
        check(panel.undo(t0) == CloneSceneOutcome::Changed && text(scenes) == original,
              "one Undo restores the whole scene");
        check(!panel.can_undo() && panel.can_redo(), "undo moved to redo");
        check(panel.redo(t0) == CloneSceneOutcome::Changed && text(scenes) == edited,
              "one Redo applies it all again");
        check(panel.apply(2, panel.fields(2), t0) == CloneSceneOutcome::Unchanged,
              "same fields: nothing to change");
        check(panel.apply(2, {"Talk", "0:01.250", "0:03.000", "0:07"}, t0) ==
                  CloneSceneOutcome::Changed && ws.editor().undo_depth() == 4,
              "only the changed field is one step");
        check(!panel.can_redo(), "a new edit clears redo");
    }

    // 3. Refusals change nothing.
    {
        auto scenes = project_scenes();
        CloneModeWorkspace ws(scenes, {});
        CloneScenePanel panel(ws);
        const CloneSceneFields ok{"Name", "0:00", "0:01", "0:00"};
        refused(panel, scenes, 9, ok, CloneSceneOutcome::NoScene, "missing scene");
        refused(panel, scenes, 0, ok, CloneSceneOutcome::NoScene, "no selection");
        refused(panel, scenes, 1, {"", "0:00", "0:01", "0:00"}, CloneSceneOutcome::BadName, "empty name");
        refused(panel, scenes, 1, {std::string(129, 'x'), "0:00", "0:01", "0:00"},
                CloneSceneOutcome::BadName, "long name");
        refused(panel, scenes, 1, {"N", "abc", "0:01", "0:00"}, CloneSceneOutcome::BadTime, "bad from");
        refused(panel, scenes, 1, {"N", "0:00", "1:75", "0:00"}, CloneSceneOutcome::BadTime, "bad to");
        refused(panel, scenes, 1, {"N", "0:00", "0:01", "25:00:00"}, CloneSceneOutcome::BadTime, "place past a day");
        refused(panel, scenes, 1, {"N", "0:02", "0:02", "0:00"}, CloneSceneOutcome::BadRange, "empty range");
        refused(panel, scenes, 1, {"N", "0:03", "0:02", "0:00"}, CloneSceneOutcome::BadRange, "backwards range");
        refused(panel, scenes, 1, {"N", "0:00", "0:10", "23:59:55"}, CloneSceneOutcome::BadRange,
                "ends past a day");
        check(!panel.can_undo(), "no history from refusals");
    }

    // 4. Near the end of the day, trim and move must go in the right order.
    {
        VideoSceneList scenes;
        scenes.add({1, 5, 0, 1000, day - 1000, "Last", ""});
        CloneModeWorkspace ws(scenes, {});
        CloneScenePanel panel(ws);
        // Grow by 9 s while moving 9 s earlier: trimming first would end past a day.
        check(panel.apply(1, {"Last", "0:00", "0:10", cs::format_ms(day - 10000)}, t0) ==
                  CloneSceneOutcome::Changed, "grow and move earlier at the end");
        check(scenes.find(1)->source_end_ms == 10000 &&
              scenes.find(1)->timeline_start_ms == day - 10000, "grown at the end");
        // Shrink while moving later: moving first would end past a day.
        check(panel.apply(1, {"Last", "0:00", "0:00.500", cs::format_ms(day - 500)}, t0) ==
                  CloneSceneOutcome::Changed, "shrink and move later at the end");
        check(scenes.find(1)->timeline_start_ms == day - 500, "shrunk at the end");
        check(panel.undo(t0) == CloneSceneOutcome::Changed &&
              panel.undo(t0) == CloneSceneOutcome::Changed &&
              scenes.find(1)->source_end_ms == 1000 &&
              scenes.find(1)->timeline_start_ms == day - 1000, "both undone");
    }

    // 5. Duplicate and delete, one Undo each.
    {
        auto scenes = project_scenes();
        CloneModeWorkspace ws(scenes, {});
        CloneScenePanel panel(ws);
        const auto original = text(scenes);
        const auto id = panel.duplicate(3, t0);
        check(id == 4, "duplicate gets the next id");
        const auto* copy = scenes.find(id);
        check(copy && copy->name == "Chase copy" && copy->timeline_start_ms == 4000 &&
              copy->source_start_ms == 2000 && copy->source_end_ms == 4000,
              "copy placed right after the original");
        check(ws.selected_scene_id() == id, "copy selected");
        check(panel.duplicate(99, t0) == 0, "duplicate of a missing scene refused");
        check(panel.undo(t0) == CloneSceneOutcome::Changed && text(scenes) == original,
              "one Undo removes the copy");
        check(ws.selected_scene_id() == 0, "selection dropped with the copy");
        check(panel.remove(2, t0) && !scenes.find(2), "delete");
        check(!panel.remove(2, t0), "delete twice refused");
        check(panel.undo(t0) == CloneSceneOutcome::Changed && text(scenes) == original,
              "Undo brings the scene back");
        // A copy of a 128-byte name keeps the name.
        VideoSceneList long_names;
        long_names.add({1, 5, 0, 1000, 0, std::string(128, 'n'), ""});
        CloneModeWorkspace ws2(long_names, {});
        CloneScenePanel panel2(ws2);
        const auto id2 = panel2.duplicate(1, t0);
        check(id2 && long_names.find(id2)->name == std::string(128, 'n'), "long name kept");
        check(ws2.editor().undo_depth() == 1, "no rename step for a long name");
    }

    // 6. More actions than the editor remembers: Undo stops at whole actions.
    {
        auto scenes = project_scenes();
        CloneModeWorkspace ws(scenes, {});
        CloneScenePanel panel(ws);
        std::vector<std::string> states{text(scenes)};
        for (int i = 0; i < 80; ++i) {
            const auto from = static_cast<std::uint64_t>(i % 7) * 100U;
            const CloneSceneFields f{"Step " + std::to_string(i), cs::format_ms(from),
                                     cs::format_ms(from + 500U + static_cast<std::uint64_t>(i)),
                                     cs::format_ms(static_cast<std::uint64_t>(i) * 37U)};
            if (panel.apply(1 + static_cast<std::uint64_t>(i % 3), f, t0) == CloneSceneOutcome::Changed)
                states.push_back(text(scenes));
        }
        check(states.size() > 70, "most history edits applied");
        std::size_t back = states.size() - 1;
        int undone = 0;
        while (panel.can_undo()) {
            check(panel.undo(t0) == CloneSceneOutcome::Changed, "undo in history");
            --back;
            ++undone;
            check(text(scenes) == states[back], "every Undo lands on a whole earlier state");
        }
        check(undone > 20 && ws.editor().undo_depth() < 3, "undid what the editor kept");
        check(panel.undo(t0) == CloneSceneOutcome::NothingToUndo, "then nothing");
        while (panel.can_redo()) panel.redo(t0);
        check(text(scenes) == states.back(), "redo returns to the last edit");
    }

    // 7. Random edits agree with the Qt panel's all-or-nothing edit_scene.
    {
        std::mt19937_64 rng(20261218);
        int changed = 0, refused_count = 0;
        for (int round = 0; round < 200; ++round) {
            VideoSceneList scenes;
            const int count = 1 + static_cast<int>(rng() % 5);
            for (int i = 1; i <= count; ++i) {
                const std::uint64_t a = rng() % 60000U, len = 1U + rng() % 30000U;
                const std::uint64_t at = (rng() % 4 == 0) ? day - len - rng() % 2000U : rng() % 90000U;
                scenes.add({static_cast<std::uint64_t>(i), 9, a, a + len, at,
                            "S" + std::to_string(i), ""});
            }
            CloneModeWorkspace ws(scenes, {});
            CloneScenePanel panel(ws);
            const auto original = text(scenes);
            for (int step = 0; step < 15; ++step) {
                const auto id = 1U + rng() % static_cast<std::uint64_t>(count + 1);
                const std::uint64_t from = rng() % 70000U;
                const std::uint64_t to = rng() % 8 == 0 ? from : from + 1U + rng() % 40000U;
                const std::uint64_t place = rng() % 3 == 0 ? day - (to - from) - rng() % 3000U
                                                           : rng() % 100000U;
                const std::string name = rng() % 10 == 0 ? std::string() : "N" + std::to_string(rng() % 4);
                auto trial = scenes;
                const bool trial_ok = cs::edit_scene(trial, id, name, from, to, place);
                const auto before = text(scenes);
                const auto got = panel.apply(id, {name, cs::format_ms(from), cs::format_ms(to),
                                                  cs::format_ms(place)}, t0);
                if (got == CloneSceneOutcome::Changed) {
                    ++changed;
                    check(trial_ok && text(scenes) == text(trial), "applied exactly what edit_scene gives");
                } else {
                    ++refused_count;
                    check(text(scenes) == before, "refused or unchanged edits change nothing");
                    check(!trial_ok || text(trial) == before, "refused only when edit_scene refuses");
                }
            }
            while (panel.can_undo()) panel.undo(t0);
            check(text(scenes) == original, "undo everything returns to the start");
        }
        check(changed > 1000 && refused_count > 300, "random edits cover both outcomes");
    }

    // 8. Panel edits autosave and come back as a recovery offer.
    {
        const auto root = fresh_root("mtb_clone_scene_panel_test");
        {
            auto scenes = project_scenes();
            CloneModeWorkspace ws(scenes, root, ms(300));
            CloneScenePanel panel(ws);
            check(!ws.check_recovery().available, "fresh project: no offer");
            check(panel.apply(3, {"Escape", "0:02", "0:05", "0:02"}, t0) ==
                      CloneSceneOutcome::Changed, "edit before a crash");
            check(!ws.poll(t0 + ms(299)) && ws.poll(t0 + ms(300)), "autosaved after the delay");
        }
        auto scenes = project_scenes();
        CloneModeWorkspace ws(scenes, root, ms(300));
        CloneScenePanel panel(ws);
        const auto offer = ws.check_recovery();
        check(offer.available && offer.recovered_scenes == 3, "offer on reopen");
        check(ws.accept_recovery(), "accept");
        panel.forget_history();
        check(scenes.find(3)->name == "Escape" && scenes.find(3)->source_end_ms == 5000,
              "recovered edit in place");
        check(ws.selected_scene_id() == 3, "selection recovered");
        check(!panel.can_undo(), "no undo across recovery");
        check(ws.project_saved(), "save retires the snapshot");
        std::error_code ec;
        std::filesystem::remove_all(root, ec);
    }

    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::puts("clone_scene_panel_test passed");
    return 0;
}
