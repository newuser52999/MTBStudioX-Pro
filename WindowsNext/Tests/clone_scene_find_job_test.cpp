// Find scenes in the native Video scenes window, without a window or Media
// Foundation: the worker thread, cancel, a failed read, edits made while the
// video is read, a result for another project, a recovery offer still open,
// Undo cleared, the recovery snapshot written at once, and a job dropped by
// closing the window.

#include "../Source/AppShell/clone_scene_find_job.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <thread>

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
using mtb::app::CloneSceneFindDone;
using mtb::app::CloneSceneFindJob;
using mtb::app::CloneScenePanel;
using mtb::media::VideoSceneList;
namespace cs = mtb::editor::clone_scenes;
using ms = std::chrono::milliseconds;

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

// What main.cpp's work does, with the fake reader in place of the MP4.
CloneSceneFindJob::Work fake_work(std::uint64_t asset, std::uint64_t duration,
                                  std::atomic<int>* gate = nullptr)
{
    return [asset, duration, gate](VideoSceneList& list, const std::atomic<bool>& cancel) {
        auto read = [gate](std::uint64_t t, mtb::RgbaImage& f) {
            // gate: 0 = hold before the first frame, 1 = run
            while (gate && gate->load() == 0) std::this_thread::sleep_for(ms(1));
            return fake_reader(t, f);
        };
        return cs::find_scenes(list, asset, duration, mtb::app::cancellable_reader(read, cancel));
    };
}

CloneSceneFindDone finish(CloneSceneFindJob& job)
{
    for (int i = 0; i < 5000; ++i) {
        if (auto done = job.poll()) return std::move(*done);
        job.wait_for(ms(2));
    }
    check(false, "job finishes within 10 s");
    return {};
}

VideoSceneList project_scenes()
{
    VideoSceneList scenes;
    scenes.add({1, 50, 0, 3000, 0, "Other video", ""});
    scenes.add({2, 77, 0, 1000, 3000, "Old scene of 77", ""});
    return scenes;
}

std::size_t scenes_of(const VideoSceneList& list, std::uint64_t asset)
{
    std::size_t n = 0U;
    for (const auto& s : list.scenes()) n += s.source_video_asset_id == asset ? 1U : 0U;
    return n;
}

std::filesystem::path temp_root(const char* name)
{
    auto root = std::filesystem::temp_directory_path() /
                (std::string("mtb_find_job_") + name + "_" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::remove_all(root);
    std::filesystem::create_directories(root);
    return root;
}
} // namespace

int main()
{
    const auto t0 = CloneModeWorkspace::Clock::now();

    // 1. Found scenes replace this video's scenes; others stay; Undo cleared;
    //    the snapshot holds the new list straight away; project unsaved.
    {
        const auto root = temp_root("basic");
        auto list = project_scenes();
        CloneModeWorkspace workspace(list, root, ms(1200));
        CloneScenePanel panel(workspace);
        check(panel.apply(1, {"Renamed", "0:00.000", "0:03.000", "0:00.000"}, t0) ==
                  mtb::app::CloneSceneOutcome::Changed, "edit before find");
        check(panel.can_undo(), "something to undo before find");
        check(panel.select(2), "select a scene that will be replaced");

        CloneSceneFindJob job;
        check(!job.busy(), "idle job");
        check(job.start(list, 77, panel.serial(), fake_work(77, 8000)), "job starts");
        check(!job.start(list, 77, panel.serial(), fake_work(77, 8000)), "second start refused while busy");
        const auto done = finish(job);
        check(!job.busy(), "collected job is idle");
        check(done.result.ok && done.result.scenes == 3 && !done.cancelled, "three scenes found");
        check(list.scenes().size() == 2U, "project untouched until commit");

        const auto report = mtb::app::commit_found_scenes(panel, done);
        check(report.changed, "committed");
        check(report.message.rfind("3 scenes found in 32 frames.", 0) == 0, "message counts scenes and frames");
        check(scenes_of(list, 77) == 3U && scenes_of(list, 50) == 1U, "77 replaced, 50 kept");
        check(list.find(1) && list.find(1)->name == "Renamed", "edit before find kept");
        check(!list.find(2), "old scene of 77 gone");
        check(!panel.can_undo() && !panel.can_redo(), "Undo cleared");
        check(workspace.selected_scene_id() == 0U, "replaced selection dropped");
        check(workspace.needs_project_save(), "project marked unsaved");
        check(workspace.capture().valid(list), "capture valid after commit");

        // A crash now: reopening offers the found scenes.
        VideoSceneList reopened = project_scenes();
        CloneModeWorkspace again(reopened, root, ms(1200));
        const auto offer = again.check_recovery();
        check(offer.available && offer.recovered_scenes == 4U, "snapshot written at commit");
        check(again.accept_recovery() && scenes_of(reopened, 77) == 3U, "recovered found scenes");

        // A second job on the same object after the first was collected.
        check(job.start(list, 50, panel.serial(), fake_work(50, 4000)), "job object reused");
        const auto second = finish(job);
        check(mtb::app::commit_found_scenes(panel, second).changed && scenes_of(list, 50) == 2U &&
              scenes_of(list, 77) == 3U, "second video found, first kept");
        std::filesystem::remove_all(root);
    }

    // 2. Edits made while the video is read survive the commit.
    {
        const auto root = temp_root("edit");
        auto list = project_scenes();
        CloneModeWorkspace workspace(list, root);
        CloneScenePanel panel(workspace);
        std::atomic<int> gate{0};
        CloneSceneFindJob job;
        check(job.start(list, 77, panel.serial(), fake_work(77, 8000, &gate)), "held job starts");
        check(panel.apply(1, {"Edited meanwhile", "0:00.500", "0:03.000", "0:00.000"}, t0) ==
                  mtb::app::CloneSceneOutcome::Changed, "edit while reading");
        check(!job.poll(), "nothing to collect while reading");
        gate = 1;
        const auto done = finish(job);
        check(mtb::app::commit_found_scenes(panel, done).changed, "committed after edit");
        check(list.find(1) && list.find(1)->name == "Edited meanwhile" &&
              list.find(1)->source_start_ms == 500, "edit made during the read kept");
        check(scenes_of(list, 77) == 3U, "found scenes in");
        std::filesystem::remove_all(root);
    }

    // 3. Cancel: stops at the next frame, nothing changes.
    {
        auto list = project_scenes();
        CloneModeWorkspace workspace(list, {});
        CloneScenePanel panel(workspace);
        std::atomic<int> gate{0};
        CloneSceneFindJob job;
        check(job.start(list, 77, panel.serial(), fake_work(77, 8000, &gate)), "job to cancel starts");
        job.cancel();
        gate = 1;
        const auto done = finish(job);
        check(done.cancelled && done.found.scenes().empty(), "reported as cancelled");
        const auto report = mtb::app::commit_found_scenes(panel, done);
        check(!report.changed && report.message.find("cancelled") != std::string::npos, "cancel changes nothing");
        check(list.scenes().size() == 2U && list.find(2), "list as before");
    }

    // 4. A failed read, an unusable length and a throwing reader.
    {
        auto list = project_scenes();
        CloneModeWorkspace workspace(list, {});
        CloneScenePanel panel(workspace);
        CloneSceneFindJob job;
        check(job.start(list, 77, panel.serial(), [](VideoSceneList& l, const std::atomic<bool>&) {
            return cs::find_scenes(l, 77, 8000, [](std::uint64_t t, mtb::RgbaImage& f) {
                return t < 4000 && fake_reader(t, f);
            });
        }), "failing job starts");
        auto done = finish(job);
        auto report = mtb::app::commit_found_scenes(panel, done);
        check(!report.changed && report.message == "The video could not be read to the end. Nothing changed.",
              "failed read message");
        check(job.start(list, 77, panel.serial(), fake_work(77, 0)), "zero-length job starts");
        report = mtb::app::commit_found_scenes(panel, finish(job));
        check(!report.changed && report.message.find("no usable length") != std::string::npos, "zero length");
        check(job.start(list, 77, panel.serial(), [](VideoSceneList&, const std::atomic<bool>&) -> cs::FindResult {
            throw std::bad_alloc();
        }), "throwing job starts");
        done = finish(job);
        check(!done.result.ok && !done.result.problem.empty(), "exception becomes a problem");
        check(!mtb::app::commit_found_scenes(panel, done).changed, "exception changes nothing");
        check(!job.start(list, 0, panel.serial(), fake_work(77, 8000)), "asset 0 refused");
        check(!job.start(list, 77, panel.serial(), {}), "no work refused");
        check(list.scenes().size() == 2U, "failures left the list alone");
    }

    // 5. Another project opened while reading: dropped.
    {
        auto list = project_scenes();
        auto workspace = std::make_unique<CloneModeWorkspace>(list, std::filesystem::path{});
        auto panel = std::make_unique<CloneScenePanel>(*workspace);
        const auto started_for = panel->serial();
        CloneSceneFindJob job;
        check(job.start(list, 77, started_for, fake_work(77, 8000)), "job starts");
        panel.reset(); workspace.reset();
        workspace = std::make_unique<CloneModeWorkspace>(list, std::filesystem::path{});
        panel = std::make_unique<CloneScenePanel>(*workspace);
        check(panel->serial() != started_for, "new project, new serial");
        const auto report = mtb::app::commit_found_scenes(*panel, finish(job));
        check(!report.changed && report.message.find("Another project") != std::string::npos, "stale result dropped");
        check(list.scenes().size() == 2U, "other project's list untouched");
    }

    // 6. A recovery offer still unanswered: refused.
    {
        const auto root = temp_root("offer");
        VideoSceneList list = project_scenes();
        {
            CloneModeWorkspace first(list, root, ms(0));
            CloneScenePanel p(first);
            check(p.remove(1, t0) && first.poll(t0 + ms(5)), "snapshot with a deleted scene");
        }
        VideoSceneList reopened = project_scenes();
        CloneModeWorkspace workspace(reopened, root, ms(0));
        CloneScenePanel panel(workspace);
        check(workspace.check_recovery().available, "offer pending");
        CloneSceneFindJob job;
        check(job.start(reopened, 77, panel.serial(), fake_work(77, 8000)), "job starts");
        const auto report = mtb::app::commit_found_scenes(panel, finish(job));
        check(!report.changed && report.message.rfind("Answer the recovery question", 0) == 0, "refused while offer open");
        check(reopened.scenes().size() == 2U, "offer list untouched");
        std::filesystem::remove_all(root);
    }

    // 7. A long read dropped by closing the window: returns promptly.
    {
        auto list = project_scenes();
        std::atomic<int> gate{0};
        auto job = std::make_unique<CloneSceneFindJob>();
        check(job->start(list, 77, 1, fake_work(77, 3600000, &gate)), "hour-long job starts");
        const auto before = std::chrono::steady_clock::now();
        job->cancel();
        gate = 1;
        job->cancel_and_wait();
        check(!job->busy() && !job->poll(), "nothing left after closing");
        job.reset();  // destructor after cancel_and_wait
        check(std::chrono::steady_clock::now() - before < std::chrono::seconds(5), "closed promptly");

        // Destroyed while running: joins without hanging.
        auto running = std::make_unique<CloneSceneFindJob>();
        check(running->start(list, 77, 1, fake_work(77, 3600000)), "job to destroy starts");
        running.reset();
        check(true, "destroyed while running");
    }

    if (failures) {
        std::fprintf(stderr, "clone_scene_find_job_test: %d failure(s)\n", failures);
        return 1;
    }
    std::puts("clone_scene_find_job_test: all checks passed");
    return 0;
}
