#pragma once
// Preview of the selected scene in the native window's Video scenes panel.
// Portable (no windows.h), so it is tested with a fake decoder.
//
//   * The position slider (0..slider_max) maps onto the selected scene's
//     source range [from, to). Its first stop is the scene's first frame and
//     its last stop the last millisecond inside the scene, so dragging never
//     shows a frame of the neighbouring scene.
//   * CloneScenePreviewJob decodes one still frame at a time on its own
//     thread. A newer request replaces one still waiting ("latest wins"), so
//     dragging the slider does not queue up a backlog of seeks; asking for
//     the frame already shown or already being decoded does nothing.
//   * The decoder is made, used and destroyed on the worker thread (Media
//     Foundation and COM are per thread on Windows) and kept between
//     requests, so stepping through one video reuses one open reader.
//   * The window resolves the video file on the UI thread and passes it with
//     the request, so the worker never reads the project's asset catalog.
//   * Closing waits a short time for a frame still being read, then leaves
//     the worker to finish it alone, so a stuck reader cannot freeze the
//     window.
//   * The window shows a finished frame only when it still belongs to what
//     is selected now (same project, scene, video and a position inside the
//     scene); preview_frame_current() makes that check.

#include "clone_scene_panel.hpp"
#include "../Core/rgba_image.hpp"
#include "../Core/video_scene_preview_controller.hpp"
#include "../Editor/clone_scene_model.hpp"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

namespace mtb::app {

inline constexpr int clone_preview_slider_max = 1000;

// Slider stop for a source position inside `scene` (clamped to the scene).
inline int clone_preview_slider_position(const mtb::media::EditableVideoScene& scene,
                                         std::uint64_t source_ms) noexcept
{
    if (scene.source_end_ms <= scene.source_start_ms) return 0;
    const auto last = scene.source_end_ms - 1U - scene.source_start_ms;
    if (last == 0U || source_ms <= scene.source_start_ms) return 0;
    const auto offset = source_ms - scene.source_start_ms;
    if (offset >= last) return clone_preview_slider_max;
    // Round to the nearest stop; offset < last <= 24 h, so no overflow.
    return static_cast<int>((offset * clone_preview_slider_max + last / 2U) / last);
}

// Source position for a slider stop (out-of-range stops are clamped).
inline std::uint64_t clone_preview_slider_ms(const mtb::media::EditableVideoScene& scene,
                                             int position) noexcept
{
    if (scene.source_end_ms <= scene.source_start_ms) return scene.source_start_ms;
    const auto last = scene.source_end_ms - 1U - scene.source_start_ms;
    if (position <= 0) return scene.source_start_ms;
    if (position >= clone_preview_slider_max) return scene.source_start_ms + last;
    return scene.source_start_ms +
           (last * static_cast<std::uint64_t>(position) + clone_preview_slider_max / 2U) /
               clone_preview_slider_max;
}

// "0:01.250 in the video, 0:00.250 into the scene" for the label under the
// picture, or empty when the position is outside the scene.
inline std::string clone_preview_position_text(const mtb::media::EditableVideoScene& scene,
                                               std::uint64_t source_ms)
{
    if (source_ms < scene.source_start_ms || source_ms >= scene.source_end_ms) return {};
    return editor::clone_scenes::format_ms(source_ms) + " in the video, " +
           editor::clone_scenes::format_ms(source_ms - scene.source_start_ms) +
           " into the scene";
}

struct CloneScenePreviewFrame {
    std::uint64_t panel_serial = 0U;
    mtb::media::VideoScenePreviewRequest request;
    mtb::RgbaImage image;      // RGBA, empty when the frame could not be read
    std::string problem;       // why, when image is empty
};

// True when `frame` still shows what the panel has selected now.
inline bool preview_frame_current(CloneScenePanel& panel, const CloneScenePreviewFrame& frame)
{
    if (frame.panel_serial != panel.serial() || !frame.request.valid) return false;
    const auto id = panel.workspace().selected_scene_id();
    if (id == 0U || id != frame.request.scene_id) return false;
    const auto* scene = panel.workspace().editor().scenes().find(id);
    return scene && scene->source_video_asset_id == frame.request.source_video_asset_id &&
           frame.request.source_position_ms >= scene->source_start_ms &&
           frame.request.source_position_ms < scene->source_end_ms;
}

class CloneScenePreviewJob final {
public:
    // Lives on the worker thread only. frame() reads the picture of `asset`
    // (stored in `file`) at `source_ms`; false when it cannot.
    struct Decoder {
        virtual ~Decoder() = default;
        virtual bool frame(std::uint64_t asset, const std::filesystem::path& file,
                           std::uint64_t source_ms, mtb::RgbaImage& out) = 0;
    };
    // Called on the worker thread; null when the video system cannot start.
    using MakeDecoder = std::function<std::unique_ptr<Decoder>()>;

    // How long closing waits for a frame still being read before it lets the
    // worker finish on its own; the window never freezes on a stuck reader.
    static constexpr std::chrono::milliseconds default_stop_wait{2000};

private:
    struct Ask {
        std::uint64_t panel_serial = 0U;
        mtb::media::VideoScenePreviewRequest request;
        std::filesystem::path file;
    };

    // Shared with the worker, so a worker left to finish on its own after
    // stop() never touches the job (or a new worker's state).
    struct State {
        MakeDecoder make;
        std::mutex mutex;
        std::condition_variable wake;
        std::condition_variable idle;
        std::optional<Ask> waiting;   // the newest request not yet started
        std::optional<Ask> working;   // the one being decoded now
        std::optional<Ask> last;      // the last one asked for (dedupe)
        std::optional<CloneScenePreviewFrame> done;
        bool stop = false;
        bool exited = false;          // the worker has closed its decoder
    };

    MakeDecoder make_;
    std::shared_ptr<State> state_;
    std::thread thread_;

    static bool same(const Ask& a, const Ask& b) noexcept
    {
        return a.panel_serial == b.panel_serial && a.request.valid == b.request.valid &&
               a.request.scene_id == b.request.scene_id &&
               a.request.source_video_asset_id == b.request.source_video_asset_id &&
               a.request.source_position_ms == b.request.source_position_ms &&
               a.file == b.file;
    }

    static void run(const std::shared_ptr<State>& state)
    {
        std::unique_ptr<Decoder> decoder;
        bool tried = false;
        for (;;) {
            Ask ask;
            {
                std::unique_lock<std::mutex> lock(state->mutex);
                state->wake.wait(lock, [&] { return state->stop || state->waiting.has_value(); });
                if (state->stop) break;
                ask = *state->waiting;
                state->waiting.reset();
                state->working = ask;
            }
            CloneScenePreviewFrame result;
            result.panel_serial = ask.panel_serial;
            result.request = ask.request;
            try {
                if (!tried) {
                    tried = true;
                    if (state->make) decoder = state->make();
                }
                if (!decoder)
                    result.problem = "Video preview is not available (Windows Media Foundation).";
                else if (!decoder->frame(ask.request.source_video_asset_id, ask.file,
                                         ask.request.source_position_ms, result.image) ||
                         result.image.width == 0U || result.image.height == 0U ||
                         result.image.pixels.size() !=
                             static_cast<std::size_t>(result.image.width) * result.image.height * 4U) {
                    result.image = {};
                    result.problem = "This frame could not be read.";
                }
            } catch (const std::exception&) {
                result.image = {};
                result.problem = "The preview stopped: out of memory or the video could not be read.";
            } catch (...) {
                result.image = {};
                result.problem = "The preview stopped unexpectedly.";
            }
            std::lock_guard<std::mutex> lock(state->mutex);
            if (!state->stop) state->done = std::move(result);
            state->working.reset();
            state->idle.notify_all();
        }
        // The decoder is destroyed here, on the thread that made it.
        try { decoder.reset(); } catch (...) {}
        std::lock_guard<std::mutex> lock(state->mutex);
        state->exited = true;
        state->idle.notify_all();
    }

    std::shared_ptr<State> fresh_state() const
    {
        auto state = std::make_shared<State>();
        state->make = make_;
        return state;
    }

public:
    explicit CloneScenePreviewJob(MakeDecoder make = {})
        : make_(std::move(make)), state_(fresh_state()) {}
    CloneScenePreviewJob(const CloneScenePreviewJob&) = delete;
    CloneScenePreviewJob& operator=(const CloneScenePreviewJob&) = delete;
    ~CloneScenePreviewJob() { stop(); }

    // Only while stopped (the window sets it once before the first request).
    bool set_decoder(MakeDecoder make)
    {
        if (thread_.joinable()) return false;
        make_ = std::move(make);
        state_->make = make_;
        return true;
    }

    // Asks for the frame of `request` from `file`. Returns false when the
    // request is invalid, the file is empty or no thread could be started;
    // true when it was queued, is being decoded or was the last one asked for.
    bool request(std::uint64_t panel_serial, const mtb::media::VideoScenePreviewRequest& request,
                 const std::filesystem::path& file)
    {
        if (!request.valid || request.source_video_asset_id == 0U || file.empty()) return false;
        const Ask ask{panel_serial, request, file};
        {
            std::lock_guard<std::mutex> lock(state_->mutex);
            if (state_->last && same(*state_->last, ask)) return true;
            state_->last = ask;
            state_->waiting = ask;  // replaces an older request still waiting
        }
        if (!thread_.joinable()) {
            try {
                thread_ = std::thread([state = state_] { run(state); });
            } catch (...) {
                std::lock_guard<std::mutex> lock(state_->mutex);
                state_->waiting.reset();
                state_->last.reset();
                return false;
            }
        }
        state_->wake.notify_one();
        return true;
    }

    // Forget the last request, so asking for the same frame again decodes it
    // (after the scene list or the project changed).
    void forget() noexcept
    {
        try {
            std::lock_guard<std::mutex> lock(state_->mutex);
            state_->last.reset();
        } catch (...) {}
    }

    bool busy() const
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        return state_->waiting.has_value() || state_->working.has_value();
    }

    // Non-blocking: the newest finished frame, once.
    std::optional<CloneScenePreviewFrame> poll()
    {
        std::lock_guard<std::mutex> lock(state_->mutex);
        auto out = std::move(state_->done);
        state_->done.reset();
        return out;
    }

    // Waits until nothing is waiting or being decoded (tests, self-test).
    bool wait_idle(std::chrono::milliseconds timeout)
    {
        std::unique_lock<std::mutex> lock(state_->mutex);
        return state_->idle.wait_for(lock, timeout,
                                     [this] { return !state_->waiting && !state_->working; });
    }

    // Closing the window: drop what waits and any result, and end the
    // worker (which closes the decoder). A frame still being read gets up to
    // `wait`; after that the worker is left to finish it and exit on its
    // own, with its own state, and the next request starts a new worker.
    // Returns false when the worker was left running.
    bool stop(std::chrono::milliseconds wait = default_stop_wait) noexcept
    {
        bool joined = true;
        try {
            const auto state = state_;
            bool exited = false;
            {
                std::unique_lock<std::mutex> lock(state->mutex);
                state->stop = true;
                state->waiting.reset();
                state->done.reset();
                state->wake.notify_all();
                if (thread_.joinable())
                    exited = state->idle.wait_for(lock, wait, [&] { return state->exited; });
            }
            if (thread_.joinable()) {
                if (exited) thread_.join();
                else { thread_.detach(); joined = false; }
            }
            state_ = fresh_state();
        } catch (...) {
            joined = false;
        }
        return joined;
    }
};

} // namespace mtb::app
