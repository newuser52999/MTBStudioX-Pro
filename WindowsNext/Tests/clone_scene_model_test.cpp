// Clone Mode video scene panel model (Qt-free part of the editor panel):
// time text, rows, all-or-nothing edits, duplicate IDs and scene finding
// with a fake frame reader.

#include "../Source/Editor/clone_scene_model.hpp"

#include <cstdio>
#include <string>

namespace {
int failures = 0;
void check(bool ok, const char* what)
{
    if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what); ++failures; }
}
namespace cs = mtb::editor::clone_scenes;
using mtb::media::VideoSceneList;

// Solid colour frames: red until 2 s, green until 5 s, blue after.
bool fake_reader(std::uint64_t t, mtb::RgbaImage& f)
{
    f.width = 8; f.height = 8;
    f.pixels.assign(8 * 8 * 4, 0);
    const int channel = t < 2000 ? 0 : (t < 5000 ? 1 : 2);
    for (std::size_t i = 0; i < f.pixels.size(); i += 4) {
        f.pixels[i + channel] = 255;
        f.pixels[i + 3] = 255;
    }
    return true;
}
} // namespace

int main()
{
    // Time text
    check(cs::format_ms(0) == "0:00.000", "format zero");
    check(cs::format_ms(4250) == "0:04.250", "format seconds");
    check(cs::format_ms(3723004) == "1:02:03.004", "format hours");
    std::uint64_t v = 7;
    check(cs::parse_ms("4", v) && v == 4000, "parse seconds");
    check(cs::parse_ms(" 4.25 ", v) && v == 4250, "parse fraction, spaces");
    check(cs::parse_ms("1:05", v) && v == 65000, "parse m:ss");
    check(cs::parse_ms("1:02:03.004", v) && v == 3723004, "parse h:mm:ss.mmm");
    check(cs::parse_ms("0:04.250", v) && v == 4250, "parse own format");
    for (std::uint64_t ms : {0ULL, 999ULL, 61001ULL, 3599999ULL, 86400000ULL}) {
        std::uint64_t back = 1;
        check(cs::parse_ms(cs::format_ms(ms), back) && back == ms, "round trip");
    }
    v = 7;
    for (const char* bad : {"", "abc", "1:60", "1:2:3:4", "4.", "4.1234", "-1", "1::2",
                            "25:00:00", "99999999999999999999", ":5", "5:"})
        check(!cs::parse_ms(bad, v) && v == 7, bad);

    // Rows and edits
    VideoSceneList scenes;
    scenes.add({10, 77, 0, 2000, 0, "Intro", ""});
    scenes.add({11, 77, 2000, 5000, 2000, "Talk", ""});
    check(cs::row_text(*scenes.find(11)) == "Talk   0:02.000 to 0:05.000 (3.0 s) at 0:02.000", "row");
    check(cs::next_scene_id(scenes) == 12, "next id");

    check(cs::edit_scene(scenes, 11, "Talk 2", 2500, 4500, 6000), "edit all fields");
    const auto* t = scenes.find(11);
    check(t && t->name == "Talk 2" && t->source_start_ms == 2500 && t->source_end_ms == 4500 &&
          t->timeline_start_ms == 6000, "edit applied");
    const auto before = scenes.scenes().size();
    check(!cs::edit_scene(scenes, 11, "", 2500, 4500, 6000), "empty name refused");
    check(!cs::edit_scene(scenes, 11, "Bad", 4500, 4500, 6000), "empty range refused");
    check(!cs::edit_scene(scenes, 11, "Bad", 0, 1000, cs::max_ms), "past 24 h refused");
    check(!cs::edit_scene(scenes, 99, "Bad", 0, 1000, 0), "unknown id refused");
    t = scenes.find(11);
    check(t && t->name == "Talk 2" && scenes.scenes().size() == before, "refused edits change nothing");

    std::uint64_t copy_id = 0;
    check(cs::duplicate_scene(scenes, 11, &copy_id) && copy_id == 12, "duplicate");
    const auto* c = scenes.find(copy_id);
    check(c && c->name == "Talk 2 copy" && c->timeline_start_ms == 8000 &&
          c->source_start_ms == 2500 && c->source_end_ms == 4500, "duplicate follows original");
    check(!cs::duplicate_scene(scenes, 99), "duplicate unknown");

    VideoSceneList huge;
    huge.add({UINT64_MAX, 1, 0, 10, 0, "Max", ""});
    const auto id = cs::next_scene_id(huge);
    check(id != 0 && !huge.find(id), "next id with UINT64_MAX in use");

    // Options
    check(cs::find_options(10000).interval_ms == 250, "short clip: 250 ms");
    const auto long_clip = cs::find_options(3600000);
    check(long_clip.duration_ms / long_clip.interval_ms <= long_clip.max_frames, "long clip fits");

    // Finding scenes: other videos' scenes kept, this video's replaced
    VideoSceneList list;
    list.add({1, 50, 0, 3000, 0, "Other video", ""});
    list.add({2, 77, 0, 1000, 3000, "Old scene of 77", ""});
    auto r = cs::find_scenes(list, 77, 8000, fake_reader);
    check(r.ok && r.scenes == 3 && r.frames == 32, "three scenes found");
    check(list.find(1) && list.find(1)->name == "Other video", "other video kept");
    check(!list.find(2), "old scenes of this video gone");
    std::uint64_t cuts[3]{};
    int n = 0;
    for (const auto& s : list.scenes())
        if (s.source_video_asset_id == 77 && n < 3) cuts[n++] = s.source_start_ms;
    check(n == 3 && cuts[0] == 0 && cuts[1] == 2000 && cuts[2] == 5000, "cuts at colour changes");
    for (const auto& s : list.scenes())
        if (s.source_video_asset_id == 77) check(s.timeline_start_ms >= 3000, "after kept scenes");

    // A reader that fails part way: list unchanged
    const auto snapshot = list.scenes().size();
    r = cs::find_scenes(list, 77, 8000, [](std::uint64_t t2, mtb::RgbaImage& f) {
        return t2 < 4000 && fake_reader(t2, f);
    });
    check(!r.ok && !r.problem.empty() && list.scenes().size() == snapshot, "failed read keeps list");
    r = cs::find_scenes(list, 0, 8000, fake_reader);
    check(!r.ok, "asset 0 refused");
    r = cs::find_scenes(list, 77, 0, fake_reader);
    check(!r.ok, "zero length refused");

    // Merging on the UI thread after the list changed during the read
    {
        VideoSceneList now;
        now.add({1, 50, 0, 3000, 0, "Other video", ""});
        now.add({5, 60, 0, 4000, 3000, "Added meanwhile", ""});
        now.add({7, 77, 0, 1000, 9000, "Old 77", ""});
        VideoSceneList found;
        found.add({5, 77, 0, 2000, 3000, "Found A", ""});      // id clashes with scene 5
        found.add({6, 77, 2000, 8000, 5000, "Found B", ""});
        found.add({9, 50, 0, 100, 20000, "Stale other", ""});  // not this video: ignored
        check(cs::replace_video_scenes(now, 77, found), "merge");
        bool old_gone = true;
        for (const auto& s : now.scenes()) if (s.name == "Old 77") old_gone = false;
        check(now.scenes().size() == 4 && old_gone && now.find(5)->name == "Added meanwhile",
              "merge keeps the new scene, drops old 77, ignores other videos in found");
        std::uint64_t a = 0, b = 0;
        for (const auto& s : now.scenes()) {
            if (s.name == "Found A") a = s.timeline_start_ms;
            if (s.name == "Found B") b = s.timeline_start_ms;
        }
        check(a == 7000 && b == 9000, "found scenes start after kept ones, spacing kept");
        VideoSceneList full_found;
        full_found.add({1, 77, 0, 1000, 0, "Too late", ""});
        VideoSceneList near_end;
        near_end.add({2, 50, 0, 1000, cs::max_ms - 1000, "At the end", ""});
        const auto copy = near_end.scenes().size();
        check(!cs::replace_video_scenes(near_end, 77, full_found) && near_end.scenes().size() == copy,
              "no room after the last scene: unchanged");
    }

    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::puts("clone_scene_model_test: all checks passed");
    return 0;
}
