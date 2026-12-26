// Preview of the selected scene in the native window's Video scenes panel:
// slider stops map onto the scene and never past it, the position label,
// "latest wins" decoding on one worker thread (no backlog while dragging),
// no repeat decode of the frame already asked for, the decoder made, used
// and destroyed on the worker thread and kept between requests, failures and
// exceptions reported as text, and stale frames (another scene, another
// project, a scene trimmed or deleted meanwhile) refused by
// preview_frame_current().

#include "../Source/AppShell/clone_scene_preview.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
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
using mtb::app::CloneScenePanel;
using mtb::app::CloneScenePreviewJob;
using mtb::media::EditableVideoScene;
using mtb::media::VideoScenePreviewRequest;
using mtb::media::VideoSceneList;
using namespace std::chrono_literals;
constexpr int top = mtb::app::clone_preview_slider_max;

std::filesystem::path fresh_root(const char* name)
{
    namespace fs = std::filesystem;
    const auto root = fs::temp_directory_path() / name;
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    return fs::canonical(root);
}

// A fake reader: the frame's red channel says which asset, its size encodes
// the position (width = 1 + ms % 97), so a test can tell frames apart.
struct Log {
    std::mutex mutex;
    std::vector<std::uint64_t> positions;
    std::vector<std::string> files;
    std::thread::id made_on, used_on, destroyed_on;
    std::atomic<int> made{0}, destroyed{0};
    std::atomic<bool> gate_open{true};
    std::atomic<int> waiting_at_gate{0};
};

struct FakeDecoder final : CloneScenePreviewJob::Decoder {
    Log* log;
    explicit FakeDecoder(Log* l) : log(l)
    {
        log->made_on = std::this_thread::get_id();
        ++log->made;
    }
    ~FakeDecoder() override
    {
        log->destroyed_on = std::this_thread::get_id();
        ++log->destroyed;
    }
    bool frame(std::uint64_t asset, const std::filesystem::path& file, std::uint64_t ms,
               mtb::RgbaImage& out) override
    {
        log->used_on = std::this_thread::get_id();
        ++log->waiting_at_gate;
        while (!log->gate_open.load()) std::this_thread::sleep_for(1ms);
        --log->waiting_at_gate;
        {
            std::lock_guard<std::mutex> lock(log->mutex);
            log->positions.push_back(ms);
            log->files.push_back(file.filename().string());
        }
        if (ms == 666U) return false;                      // unreadable frame
        if (ms == 667U) throw std::runtime_error("decoder broke");
        if (ms == 668U) { out.width = 4; out.height = 4; out.pixels.resize(3); return true; } // lies
        out.width = 1U + static_cast<unsigned>(ms % 97U);
        out.height = 2U;
        out.pixels.assign(static_cast<std::size_t>(out.width) * out.height * 4U,
                          static_cast<std::uint8_t>(asset));
        return true;
    }
};

VideoScenePreviewRequest ask(std::uint64_t scene, std::uint64_t asset, std::uint64_t ms)
{
    return {scene, asset, ms, true};
}

void slider()
{
    const EditableVideoScene s{1, 77, 2000, 4001, 0, "Chase", ""};  // last ms 4000
    check(mtb::app::clone_preview_slider_ms(s, 0) == 2000U, "slider start is the scene's first frame");
    check(mtb::app::clone_preview_slider_ms(s, top) == 4000U, "slider end is the last ms inside the scene");
    check(mtb::app::clone_preview_slider_ms(s, top / 2) == 3000U, "slider middle");
    check(mtb::app::clone_preview_slider_ms(s, -5) == 2000U && mtb::app::clone_preview_slider_ms(s, top + 9) == 4000U,
          "slider stops outside 0..max are clamped");
    check(mtb::app::clone_preview_slider_position(s, 2000) == 0 &&
          mtb::app::clone_preview_slider_position(s, 4000) == top &&
          mtb::app::clone_preview_slider_position(s, 3000) == top / 2,
          "positions map back onto stops");
    check(mtb::app::clone_preview_slider_position(s, 10) == 0 &&
          mtb::app::clone_preview_slider_position(s, 999999) == top,
          "positions outside the scene are clamped");
    bool round_trip = true, inside = true;
    for (int p = 0; p <= top; ++p) {
        const auto ms = mtb::app::clone_preview_slider_ms(s, p);
        inside = inside && ms >= s.source_start_ms && ms < s.source_end_ms;
        round_trip = round_trip && mtb::app::clone_preview_slider_position(s, ms) == p;
    }
    check(inside, "every stop is inside the scene");
    check(round_trip, "every stop maps back to itself when the scene is long enough");

    // A scene shorter than the slider: every stop still lands inside it.
    const EditableVideoScene shorty{2, 77, 500, 503, 0, "Blink", ""};
    bool short_inside = true;
    for (int p = 0; p <= top; ++p) {
        const auto ms = mtb::app::clone_preview_slider_ms(shorty, p);
        short_inside = short_inside && ms >= 500U && ms < 503U;
    }
    check(short_inside, "a 3 ms scene keeps every stop inside");
    const EditableVideoScene one{3, 77, 10, 11, 0, "One", ""};
    check(mtb::app::clone_preview_slider_ms(one, top) == 10U && mtb::app::clone_preview_slider_position(one, 10) == 0,
          "a 1 ms scene has one position");
    const EditableVideoScene day_end{4, 77, 86399000, 86400000, 0, "End", ""};
    check(mtb::app::clone_preview_slider_ms(day_end, top) == 86399999U &&
          mtb::app::clone_preview_slider_position(day_end, 86399999U) == top,
          "a scene at the 24 hour end does not overflow");

    check(mtb::app::clone_preview_position_text(s, 3250) ==
              "0:03.250 in the video, 0:01.250 into the scene",
          "position text");
    check(mtb::app::clone_preview_position_text(s, 4001).empty() &&
          mtb::app::clone_preview_position_text(s, 1999).empty(),
          "no position text outside the scene");
}

void decoding()
{
    Log log;
    CloneScenePreviewJob job([&log] { return std::make_unique<FakeDecoder>(&log); });
    check(!job.request(1, VideoScenePreviewRequest{}, "a.mp4"), "an invalid request is refused");
    check(!job.request(1, ask(1, 0, 5), "a.mp4"), "a request without a video is refused");
    check(!job.request(1, ask(1, 77, 5), std::filesystem::path()), "a request without a file is refused");
    check(log.made == 0 && !job.busy(), "nothing starts for a refused request");

    check(job.request(1, ask(1, 77, 100), "a.mp4"), "first request queued");
    check(job.wait_idle(5s), "first frame decoded");
    auto f = job.poll();
    check(f && f->problem.empty() && f->image.width == 1U + 100U % 97U && f->image.pixels[0] == 77U,
          "first frame arrives with the right picture");
    check(f && f->panel_serial == 1U && f->request.source_position_ms == 100U, "frame says what it was for");
    check(!job.poll(), "a frame is handed over once");
    check(log.made_on != std::this_thread::get_id() && log.used_on == log.made_on,
          "decoder made and used on the worker thread");

    // The same frame again: nothing decoded.
    check(job.request(1, ask(1, 77, 100), "a.mp4"), "repeat request accepted");
    check(job.wait_idle(5s) && !job.poll(), "the frame already asked for is not decoded again");
    {
        std::lock_guard<std::mutex> lock(log.mutex);
        check(log.positions.size() == 1U, "one decode so far");
    }
    // Same frame, another file (the video was reimported): decoded again.
    job.request(1, ask(1, 77, 100), "b.mp4");
    check(job.wait_idle(5s) && job.poll().has_value(), "another file for the same frame is decoded");
    {
        std::lock_guard<std::mutex> lock(log.mutex);
        check(log.files.size() == 2U && log.files[1] == "b.mp4", "the decoder is given the file asked for");
    }
    job.request(1, ask(1, 77, 100), "a.mp4");
    job.wait_idle(5s);
    job.poll();
    job.forget();
    job.request(1, ask(1, 77, 100), "a.mp4");
    check(job.wait_idle(5s) && job.poll().has_value(), "after forget() the same frame is decoded again");

    // Dragging: hold the decoder on one frame, ask for 50 more; only the
    // last one is decoded after it.
    log.gate_open = false;
    job.request(1, ask(1, 77, 200), "a.mp4");
    for (int i = 0; i < 200 && log.waiting_at_gate.load() == 0; ++i) std::this_thread::sleep_for(1ms);
    check(log.waiting_at_gate.load() == 1, "decoder busy on the first dragged frame");
    for (std::uint64_t ms = 201; ms <= 250; ++ms) job.request(1, ask(1, 77, ms), "a.mp4");
    check(job.busy(), "busy while decoding");
    log.gate_open = true;
    check(job.wait_idle(5s), "drag settles");
    f = job.poll();
    check(f && f->request.source_position_ms == 250U, "the newest frame is the one handed over");
    {
        std::lock_guard<std::mutex> lock(log.mutex);
        const std::vector<std::uint64_t> want{100, 100, 100, 100, 200, 250};
        check(log.positions == want, "a drag decodes only the frame in hand and the newest one");
    }
    check(log.made == 1, "one decoder kept between requests");

    // Failures are reported as text, and the job keeps working.
    job.request(1, ask(1, 77, 666), "a.mp4");
    job.wait_idle(5s);
    f = job.poll();
    check(f && f->image.pixels.empty() && f->problem == "This frame could not be read.", "unreadable frame");
    job.request(1, ask(1, 77, 667), "a.mp4");
    job.wait_idle(5s);
    f = job.poll();
    check(f && f->image.pixels.empty() && !f->problem.empty(), "a throwing decoder is reported");
    job.request(1, ask(1, 77, 668), "a.mp4");
    job.wait_idle(5s);
    f = job.poll();
    check(f && f->image.pixels.empty() && f->image.width == 0U && f->problem == "This frame could not be read.",
          "a frame whose size does not match its pixels is refused");
    job.request(1, ask(1, 78, 300), "a.mp4");
    job.wait_idle(5s);
    f = job.poll();
    check(f && f->problem.empty() && f->image.pixels[0] == 78U, "still works after failures, another video");

    const auto worker = log.made_on;
    job.stop();
    check(log.destroyed == 1 && log.destroyed_on == worker, "stop() destroys the decoder on its own thread");
    check(!job.busy() && !job.poll(), "nothing left after stop()");
    // Requests after stop() start a new worker (window opened again).
    job.request(1, ask(1, 77, 400), "a.mp4");
    check(job.wait_idle(5s) && job.poll().has_value() && log.made == 2, "a new worker after stop()");
}

void no_decoder()
{
    CloneScenePreviewJob job([] { return std::unique_ptr<CloneScenePreviewJob::Decoder>(); });
    job.request(1, ask(1, 77, 10), "a.mp4");
    job.wait_idle(5s);
    const auto f = job.poll();
    check(f && f->image.pixels.empty() &&
              f->problem == "Video preview is not available (Windows Media Foundation).",
          "no video system: reported once per frame, no crash");
    CloneScenePreviewJob empty;
    empty.request(1, ask(1, 77, 10), "a.mp4");
    empty.wait_idle(5s);
    check(empty.poll().has_value(), "no decoder factory at all is reported too");
    check(empty.set_decoder({}) == false, "the decoder cannot be swapped while the worker runs");
}

void closing_mid_frame()
{
    Log log;
    log.gate_open = false;
    auto job = std::make_unique<CloneScenePreviewJob>([&log] { return std::make_unique<FakeDecoder>(&log); });
    job->request(1, ask(1, 77, 10), "a.mp4");
    for (int i = 0; i < 200 && log.waiting_at_gate.load() == 0; ++i) std::this_thread::sleep_for(1ms);
    job->request(1, ask(1, 77, 20), "a.mp4");  // waiting behind it, dropped on close
    std::thread opener([&log] { std::this_thread::sleep_for(20ms); log.gate_open = true; });
    job.reset();  // destructor: finishes the frame in hand, drops the rest
    opener.join();
    std::lock_guard<std::mutex> lock(log.mutex);
    check(log.positions.size() == 1U && log.destroyed == 1, "closing finishes the frame in hand and drops the waiting one");
}

// A reader that never comes back: closing returns after the short wait, the
// worker finishes alone later, and a new request uses a new worker.
void stuck_reader()
{
    Log log;
    log.gate_open = false;
    CloneScenePreviewJob job([&log] { return std::make_unique<FakeDecoder>(&log); });
    job.request(1, ask(1, 77, 10), "a.mp4");
    for (int i = 0; i < 200 && log.waiting_at_gate.load() == 0; ++i) std::this_thread::sleep_for(1ms);
    const auto t0 = std::chrono::steady_clock::now();
    const bool joined = job.stop(50ms);
    const auto took = std::chrono::steady_clock::now() - t0;
    check(!joined && took < 2s, "closing does not wait for a stuck reader");
    check(!job.busy() && !job.poll(), "nothing is reported from the abandoned worker");

    // A new worker serves the next request while the old one is still stuck.
    Log second;
    check(job.set_decoder([&second] { return std::make_unique<FakeDecoder>(&second); }),
          "the decoder can be set again once stopped");
    job.request(1, ask(1, 77, 20), "a.mp4");
    check(job.wait_idle(5s), "a new worker answers");
    auto f = job.poll();
    check(f && f->request.source_position_ms == 20U && f->problem.empty(), "the new worker's frame arrives");
    check(log.destroyed == 0, "the stuck worker still holds its decoder");

    log.gate_open = true;  // the old reader finally returns
    for (int i = 0; i < 2000 && log.destroyed.load() == 0; ++i) std::this_thread::sleep_for(1ms);
    check(log.destroyed == 1, "the abandoned worker closes its decoder when the reader returns");
    check(!job.poll(), "its late frame is dropped");
    {
        std::lock_guard<std::mutex> lock(log.mutex);
        check(log.positions.size() == 1U, "the old worker read only its own frame");
    }
    job.stop();
    std::this_thread::sleep_for(20ms);  // let the abandoned thread finish unwinding
}

void current_frame()
{
    VideoSceneList scenes;
    scenes.add({1, 77, 0, 1000, 0, "Opening", ""});
    scenes.add({2, 77, 1000, 2000, 1000, "Dialogue", ""});
    scenes.add({3, 88, 0, 3000, 2000, "Other video", ""});
    CloneModeWorkspace workspace(scenes, fresh_root("mtb_clone_preview_test"));
    CloneScenePanel panel(workspace);
    CloneScenePanel other_project(workspace);

    check(panel.select(2), "select scene 2");
    check(workspace.seek_preview(1500), "seek inside scene 2");
    const auto request = workspace.preview_request();
    check(request.valid && request.scene_id == 2U && request.source_video_asset_id == 77U &&
              request.source_position_ms == 1500U,
          "the workspace's request is what the window asks the job for");

    mtb::app::CloneScenePreviewFrame frame{panel.serial(), request, {}, {}};
    check(mtb::app::preview_frame_current(panel, frame), "frame for the selected scene is shown");
    check(!mtb::app::preview_frame_current(other_project, frame), "frame for another project is not");
    auto wrong = frame;
    wrong.request.valid = false;
    check(!mtb::app::preview_frame_current(panel, wrong), "an invalid request is not");
    wrong = frame;
    wrong.request.source_video_asset_id = 88;
    check(!mtb::app::preview_frame_current(panel, wrong), "a frame of another video is not");

    panel.select(1);
    check(!mtb::app::preview_frame_current(panel, frame), "after choosing another scene the old frame is not shown");
    panel.select(2);
    check(mtb::app::preview_frame_current(panel, frame), "choosing it again accepts it");
    check(workspace.preview_request().source_position_ms == 1000U, "choosing a scene starts its preview at its first frame");
    workspace.seek_preview(1500);

    // Trimmed meanwhile so the position falls outside the scene.
    check(panel.apply(2, {"Dialogue", "0:01.000", "0:01.400", "0:01.000"}, {}) ==
              mtb::app::CloneSceneOutcome::Changed,
          "trim scene 2 to 1.0-1.4 s");
    check(!mtb::app::preview_frame_current(panel, frame), "a frame outside the trimmed scene is not shown");
    const auto clamped = workspace.preview_request();
    check(clamped.valid && clamped.source_position_ms == 1399U,
          "the preview position is pulled inside the trimmed scene");

    check(panel.remove(2, {}), "delete scene 2");
    check(!mtb::app::preview_frame_current(panel, frame), "a frame of a deleted scene is not shown");
}

} // namespace

int main()
{
    slider();
    decoding();
    no_decoder();
    closing_mid_frame();
    stuck_reader();
    current_frame();
    if (failures) {
        std::fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    std::puts("clone_scene_preview_test: all checks passed");
    return 0;
}
