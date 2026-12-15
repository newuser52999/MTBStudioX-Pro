#pragma once

#include "video_scene_persistence.hpp"
#include "video_scene_timeline_editor.hpp"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <system_error>

namespace mtb::media {

// Debounce policy is clock-injected: the application calls request_save after
// an edit and poll from its normal UI loop. No background thread or timer is
// created by this core helper.
class VideoSceneAutosaveDebouncer final {
public:
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

private:
    std::chrono::milliseconds delay_;
    TimePoint last_change_{};
    bool pending_ = false;

public:
    explicit VideoSceneAutosaveDebouncer(
        std::chrono::milliseconds delay = std::chrono::milliseconds(1200))
        : delay_(delay.count() < 0 ? std::chrono::milliseconds(0) : delay) {}

    void request_save(TimePoint now) noexcept
    {
        last_change_ = now;
        pending_ = true;
    }

    bool due(TimePoint now) const noexcept
    {
        return pending_ && now >= last_change_ &&
            now - last_change_ >= delay_;
    }

    void saved() noexcept { pending_ = false; }
    bool pending() const noexcept { return pending_; }
    std::chrono::milliseconds delay() const noexcept { return delay_; }
};

class VideoSceneRecoveryStore final {
    std::filesystem::path root_;
    static constexpr std::uintmax_t max_snapshot_bytes = 8U * 1024U * 1024U;

    static bool within_root(const std::filesystem::path& file,
                            const std::filesystem::path& root)
    {
        const auto relative = file.lexically_relative(root);
        if (relative.empty() || relative.is_absolute()) return false;
        const auto first = relative.begin();
        return first != relative.end() &&
            *first != std::filesystem::path("..");
    }

public:
    explicit VideoSceneRecoveryStore(const std::filesystem::path& project_root)
    {
        if (project_root.empty() || !project_root.is_absolute()) return;
        try {
            root_ = std::filesystem::canonical(project_root);
            if (!std::filesystem::is_directory(root_)) root_.clear();
        } catch (...) {
            root_.clear();
        }
    }

    bool ready() const noexcept { return !root_.empty(); }

    std::filesystem::path snapshot_path() const
    { return root_ / "Recovery" / "video_scenes.autosave"; }

    bool save(const VideoSceneList& scenes) const
    {
        if (!ready()) return false;
        std::ostringstream encoded;
        if (!save_video_scenes(encoded, scenes)) return false;
        const auto data = encoded.str();
        if (data.size() > max_snapshot_bytes) return false;

        namespace fs = std::filesystem;
        const auto directory = root_ / "Recovery";
        const auto destination = directory / "video_scenes.autosave";
        const auto temporary = directory / "video_scenes.autosave.tmp";
        const auto backup = directory / "video_scenes.autosave.bak";
        try {
            fs::create_directories(directory);
            const auto canonical_directory = fs::canonical(directory);
            if (!within_root(canonical_directory, root_) ||
                fs::exists(temporary)) return false;

            {
                std::ofstream output(temporary, std::ios::binary |
                                                   std::ios::out |
                                                   std::ios::trunc);
                if (!output) return false;
                output.write(data.data(),
                    static_cast<std::streamsize>(data.size()));
                output.flush();
                if (!output) {
                    output.close();
                    std::error_code ignored;
                    fs::remove(temporary, ignored);
                    return false;
                }
            }

            std::error_code ec;
            if (fs::exists(destination)) {
                if (fs::exists(backup)) fs::remove(backup, ec);
                ec.clear();
                fs::rename(destination, backup, ec);
                if (ec) {
                    fs::remove(temporary, ec);
                    return false;
                }
            }
            ec.clear();
            fs::rename(temporary, destination, ec);
            if (ec) {
                if (fs::exists(backup)) {
                    std::error_code rollback;
                    fs::rename(backup, destination, rollback);
                }
                std::error_code ignored;
                fs::remove(temporary, ignored);
                return false;
            }
            return true;
        } catch (...) {
            std::error_code ignored;
            fs::remove(temporary, ignored);
            return false;
        }
    }

    bool restore(VideoSceneList& destination) const
    {
        if (!ready()) return false;
        namespace fs = std::filesystem;
        const auto directory = root_ / "Recovery";
        const fs::path candidates[] = {
            directory / "video_scenes.autosave",
            directory / "video_scenes.autosave.bak"
        };
        for (const auto& file : candidates) {
            try {
                if (!fs::exists(file)) continue;
                const auto canonical_file = fs::canonical(file);
                if (!within_root(canonical_file, root_) ||
                    !fs::is_regular_file(canonical_file) ||
                    fs::file_size(canonical_file) > max_snapshot_bytes)
                    continue;
                std::ifstream input(canonical_file, std::ios::binary);
                if (!input) continue;
                VideoSceneList candidate;
                if (!load_video_scenes(input, candidate)) continue;
                destination = std::move(candidate);
                return true;
            } catch (...) {
                // Try the previous committed snapshot after a corrupt primary.
            }
        }
        return false;
    }

    bool remove_snapshot() const
    {
        if (!ready()) return false;
        namespace fs = std::filesystem;
        try {
            const auto file = snapshot_path();
            if (!fs::exists(file)) return true;
            const auto canonical_file = fs::canonical(file);
            if (!within_root(canonical_file, root_) ||
                !fs::is_regular_file(canonical_file)) return false;
            return fs::remove(canonical_file);
        } catch (...) {
            return false;
        }
    }
};

// Call after editor mutations. mark_saved() and debounce.saved() are invoked
// only after the recovery snapshot has been successfully committed.
inline void request_video_scene_autosave(
    const VideoSceneTimelineEditor& editor,
    VideoSceneAutosaveDebouncer& debounce,
    VideoSceneAutosaveDebouncer::TimePoint now) noexcept
{
    if (editor.is_dirty()) debounce.request_save(now);
}

inline bool poll_video_scene_autosave(
    VideoSceneTimelineEditor& editor,
    VideoSceneAutosaveDebouncer& debounce,
    const VideoSceneRecoveryStore& recovery,
    VideoSceneAutosaveDebouncer::TimePoint now)
{
    if (!editor.is_dirty()) {
        debounce.saved();
        return false;
    }
    if (!debounce.due(now)) return false;
    if (!recovery.save(editor.scenes())) return false;
    editor.mark_saved();
    debounce.saved();
    return true;
}

} // namespace mtb::media
