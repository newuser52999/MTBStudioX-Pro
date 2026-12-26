#pragma once
// "Find scenes" for the native window's Video scenes panel. Portable (no
// windows.h), so it is tested on any compiler with a fake frame reader.
//
// The window starts a job with a copy of the project's scene list and a work
// function (on Windows: open the MP4 with Media Foundation and run
// clone_scenes::find_scenes over it). The work runs on its own thread; the
// window polls from a timer and, when the job is done, commits the result on
// the UI thread with commit_found_scenes():
//
//   - only the scenes of the video that was read are replaced; everything
//     else comes from the project's list as it is now (it may have been
//     edited while the video was read, as in the Qt panel);
//   - a result for another project (the window's project changed meanwhile)
//     is dropped;
//   - Cancel (or closing the window) stops the reader at its next frame and
//     changes nothing;
//   - the scene editor has no undoable "replace the list" step yet (Codex's
//     VideoSceneTimelineEditor), so a commit clears Undo, writes the recovery
//     snapshot at once and marks the project unsaved; the window asks first
//     when there is something to undo.

#include "clone_scene_panel.hpp"
#include "../Editor/clone_scene_model.hpp"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

namespace mtb::app {

struct CloneSceneFindDone {
    editor::clone_scenes::FindResult result;
    std::uint64_t asset = 0U;
    std::uint64_t panel_serial = 0U;      // which project's panel started it
    mtb::media::VideoSceneList found;     // the start list with this video's scenes replaced
    bool cancelled = false;
};

class CloneSceneFindJob final {
public:
    // Runs on the worker thread with a private copy of the list. Returns
    // find_scenes' result; must stop soon after `cancel` becomes true.
    using Work = std::function<editor::clone_scenes::FindResult(
        mtb::media::VideoSceneList&, const std::atomic<bool>&)>;

private:
    std::thread thread_;
    std::atomic<bool> cancel_{false};
    mutable std::mutex mutex_;
    std::condition_variable finished_;
    bool running_ = false;   // started and not yet collected by poll()
    bool done_ = false;      // the worker has stored its result
    CloneSceneFindDone result_;

    void join() noexcept
    {
        if (thread_.joinable()) {
            try { thread_.join(); } catch (...) {}
        }
    }

public:
    CloneSceneFindJob() = default;
    CloneSceneFindJob(const CloneSceneFindJob&) = delete;
    CloneSceneFindJob& operator=(const CloneSceneFindJob&) = delete;
    ~CloneSceneFindJob() { cancel_and_wait(); }

    bool busy() const
    {
        std::lock_guard<std::mutex> lock(mutex_);
        return running_;
    }

    // False when a job is still running (or not yet collected), the asset or
    // the work is missing, or no thread could be started.
    bool start(mtb::media::VideoSceneList base, std::uint64_t asset,
               std::uint64_t panel_serial, Work work)
    {
        if (asset == 0U || !work) return false;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (running_) return false;
        }
        join();  // a collected job's thread has finished already
        {
            std::lock_guard<std::mutex> lock(mutex_);
            running_ = true;
            done_ = false;
            result_ = {};
            result_.asset = asset;
            result_.panel_serial = panel_serial;
        }
        cancel_.store(false);
        try {
            thread_ = std::thread([this, list = std::move(base), work = std::move(work)]() mutable {
                editor::clone_scenes::FindResult r;
                try {
                    r = work(list, cancel_);
                } catch (const std::exception&) {
                    r = {};
                    r.problem = "Finding scenes stopped: out of memory or the video could not be read.";
                } catch (...) {
                    r = {};
                    r.problem = "Finding scenes stopped unexpectedly.";
                }
                const bool cancelled = cancel_.load();
                std::lock_guard<std::mutex> lock(mutex_);
                result_.result = std::move(r);
                result_.cancelled = cancelled;
                if (result_.result.ok && !cancelled) result_.found = std::move(list);
                done_ = true;
                finished_.notify_all();
            });
        } catch (...) {
            std::lock_guard<std::mutex> lock(mutex_);
            running_ = false;
            return false;
        }
        return true;
    }

    // Asks the worker to stop at its next frame. poll() still reports the
    // job, as cancelled.
    void cancel() noexcept { cancel_.store(true); }

    // Non-blocking. Returns the finished job once; nothing while it runs.
    std::optional<CloneSceneFindDone> poll()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (!running_ || !done_) return std::nullopt;
        }
        join();
        std::lock_guard<std::mutex> lock(mutex_);
        running_ = false;
        done_ = false;
        return std::move(result_);
    }

    // Waits up to `timeout` for the worker (the window self-test uses it).
    bool wait_for(std::chrono::milliseconds timeout)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        if (!running_) return false;
        return finished_.wait_for(lock, timeout, [this] { return done_; });
    }

    // Closing the window or the app: stop and drop the result.
    void cancel_and_wait() noexcept
    {
        cancel();
        join();
        try {
            std::lock_guard<std::mutex> lock(mutex_);
            running_ = false;
            done_ = false;
            result_ = {};
        } catch (...) {}
    }
};

// Wraps a frame reader so it reports failure once the job is cancelled;
// find_scenes then stops and changes nothing.
template<class Reader>
auto cancellable_reader(Reader& reader, const std::atomic<bool>& cancel)
{
    return [&reader, &cancel](std::uint64_t t, mtb::RgbaImage& frame) {
        return !cancel.load(std::memory_order_relaxed) && reader(t, frame);
    };
}

struct CloneSceneFindReport {
    bool changed = false;
    std::string message;
};

// Commits a finished job to the panel's project (UI thread).
inline CloneSceneFindReport commit_found_scenes(CloneScenePanel& panel,
                                                const CloneSceneFindDone& done)
{
    CloneSceneFindReport report;
    if (done.cancelled) {
        report.message = "Finding scenes was cancelled. Nothing changed.";
        return report;
    }
    if (!done.result.ok) {
        report.message = (done.result.problem.empty() ? std::string("The video could not be read.")
                                                      : done.result.problem) + " Nothing changed.";
        return report;
    }
    if (done.panel_serial != panel.serial()) {
        report.message = "Another project was opened while the video was read. Nothing changed.";
        return report;
    }
    auto next = panel.workspace().editor().scenes();
    if (!editor::clone_scenes::replace_video_scenes(next, done.asset, done.found)) {
        report.message = "The scenes do not fit in the project's scene list. Nothing changed.";
        return report;
    }
    if (!panel.workspace().replace_scenes(std::move(next))) {
        report.message = "Answer the recovery question first. Nothing changed.";
        return report;
    }
    panel.forget_history();
    report.changed = true;
    report.message = std::to_string(done.result.scenes) +
                     (done.result.scenes == 1U ? " scene" : " scenes") + " found in " +
                     std::to_string(done.result.frames) +
                     " frames. Save the project to keep them (Undo cannot take this back).";
    return report;
}

} // namespace mtb::app
