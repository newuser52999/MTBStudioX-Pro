// Video scenes panel: scenes whose source video is missing from the project
// folder are marked in the list, the check runs once per video, a throwing or
// absent check is handled, and the status note counts the missing scenes.

#include "../Source/AppShell/clone_scene_panel.hpp"

#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
int failures = 0;
int group = 0;
void check(bool ok, const char* what)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL (group %d): %s\n", group, what);
        ++failures;
    }
}

using mtb::app::CloneModeWorkspace;
using mtb::app::CloneSceneRow;
using mtb::app::CloneScenePanel;
using mtb::app::clone_scene_missing_mark;
using mtb::app::clone_scene_missing_note;
using mtb::media::VideoSceneList;

bool ends_with(const std::string& text, const std::string& tail)
{
    return text.size() >= tail.size() &&
           text.compare(text.size() - tail.size(), tail.size(), tail) == 0;
}

VideoSceneList two_videos()
{
    VideoSceneList scenes;
    scenes.add({1, 77, 0, 1000, 0, "Opening", ""});
    scenes.add({2, 88, 0, 2000, 1000, "Insert", ""});
    scenes.add({3, 77, 1000, 3000, 3000, "Chase", ""});
    return scenes;
}
} // namespace

int main()
{
    {
        group = 1;  // no check: nothing marked, same text as rows()
        auto scenes = two_videos();
        CloneModeWorkspace ws(scenes, {});
        CloneScenePanel panel(ws);
        const auto plain = panel.rows();
        const auto rows = panel.rows(mtb::app::CloneSceneVideoPresent{});
        check(rows.size() == 3U, "three rows");
        for (std::size_t i = 0; i < rows.size() && i < plain.size(); ++i) {
            check(!rows[i].video_missing, "unmarked");
            check(rows[i].text == plain[i].text, "text unchanged");
            check(rows[i].id == plain[i].id, "same order");
        }
    }
    {
        group = 2;  // one video gone: its two scenes marked, asked once each
        auto scenes = two_videos();
        CloneModeWorkspace ws(scenes, {});
        CloneScenePanel panel(ws);
        std::vector<std::uint64_t> asked;
        const auto rows = panel.rows([&](std::uint64_t asset) {
            asked.push_back(asset);
            return asset == 88U;
        });
        check(rows.size() == 3U, "three rows");
        check(asked.size() == 2U, "each video checked once");
        check(rows[0].video_missing && rows[2].video_missing, "asset 77 scenes marked");
        check(!rows[1].video_missing, "asset 88 scene not marked");
        check(ends_with(rows[0].text, clone_scene_missing_mark), "mark at the end");
        check(!ends_with(rows[1].text, clone_scene_missing_mark), "no mark on present");
        check(rows[0].text.rfind("Opening", 0) == 0, "name kept first");
        std::size_t missing = 0;
        for (const auto& r : rows) missing += r.video_missing ? 1U : 0U;
        check(missing == 2U, "two missing");
        check(clone_scene_missing_note(missing, rows.size()) ==
                  "2 of 3 scenes need a video that is missing from the project folder (marked in the list).",
              "note counts");
    }
    {
        group = 3;  // a check that throws counts as missing, and is not retried
        auto scenes = two_videos();
        CloneModeWorkspace ws(scenes, {});
        CloneScenePanel panel(ws);
        int calls = 0;
        bool ok = true;
        std::vector<CloneSceneRow> rows;
        try {
            rows = panel.rows([&](std::uint64_t asset) -> bool {
                ++calls;
                if (asset == 77U) throw std::runtime_error("disk gone");
                return true;
            });
        } catch (...) { ok = false; }
        check(ok, "exception does not escape");
        check(calls == 2, "throwing video asked once");
        check(rows.size() == 3U && rows[0].video_missing && rows[2].video_missing &&
                  !rows[1].video_missing,
              "throwing video marked missing");
    }
    {
        group = 4;  // every video present: nothing marked, no note
        auto scenes = two_videos();
        CloneModeWorkspace ws(scenes, {});
        CloneScenePanel panel(ws);
        const auto rows = panel.rows([](std::uint64_t) { return true; });
        for (const auto& r : rows) check(!r.video_missing, "none marked");
        check(clone_scene_missing_note(0U, rows.size()).empty(), "no note");
    }
    {
        group = 5;  // every scene missing, and a single scene
        check(clone_scene_missing_note(3U, 3U).rfind("All 3 scenes", 0) == 0, "all three");
        check(clone_scene_missing_note(1U, 1U).rfind("The scene's video", 0) == 0, "single");
        check(clone_scene_missing_note(1U, 4U) ==
                  "1 of 4 scenes needs a video that is missing from the project folder (marked in the list).",
              "one of four, singular verb");
        check(clone_scene_missing_note(0U, 0U).empty(), "empty list");
    }
    {
        group = 6;  // edits keep the marks in step with the list
        auto scenes = two_videos();
        CloneModeWorkspace ws(scenes, {});
        CloneScenePanel panel(ws);
        const auto now = CloneModeWorkspace::TimePoint{};
        const auto present = [](std::uint64_t asset) { return asset == 88U; };
        check(panel.remove(1U, now), "delete a missing scene");
        auto rows = panel.rows(present);
        check(rows.size() == 2U, "two left");
        std::size_t missing = 0;
        for (const auto& r : rows) missing += r.video_missing ? 1U : 0U;
        check(missing == 1U, "one missing left");
        const auto copy = panel.duplicate(2U, now);
        check(copy != 0U, "duplicate the present scene");
        rows = panel.rows(present);
        for (const auto& r : rows)
            if (r.id == copy) check(!r.video_missing, "copy of present scene not marked");
        check(panel.undo(now) == mtb::app::CloneSceneOutcome::Changed, "undo copy");
        check(panel.undo(now) == mtb::app::CloneSceneOutcome::Changed, "undo delete");
        rows = panel.rows(present);
        missing = 0;
        for (const auto& r : rows) missing += r.video_missing ? 1U : 0U;
        check(rows.size() == 3U && missing == 2U, "back to two missing of three");
    }
    if (failures) {
        std::fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    std::puts("clone_scene_missing_video_test: all checks passed");
    return 0;
}
