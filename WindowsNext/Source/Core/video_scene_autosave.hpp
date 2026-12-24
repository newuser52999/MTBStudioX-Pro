#pragma once

#include "path_within.hpp"
#include "video_scene_persistence.hpp"
#include "video_scene_timeline_editor.hpp"

#include <chrono>
#include <cmath>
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

struct VideoSceneWorkspaceState {
    std::uint64_t selected_scene_id = 0U;
    std::uint64_t timeline_scroll_ms = 0U;
    std::uint64_t preview_position_ms = 0U;
    double timeline_zoom = 1.0;

    bool valid(const VideoSceneList& scenes) const noexcept
    {
        return std::isfinite(timeline_zoom) && timeline_zoom >= 0.05 &&
            timeline_zoom <= 16.0 &&
            timeline_scroll_ms <= 86400000U &&
            preview_position_ms <= 86400000U &&
            (selected_scene_id == 0U
                ? preview_position_ms == 0U
                : (scenes.find(selected_scene_id) &&
                   preview_position_ms >=
                       scenes.find(selected_scene_id)->source_start_ms &&
                   preview_position_ms <
                       scenes.find(selected_scene_id)->source_end_ms));
    }
};

class VideoSceneRecoveryStore final {
    std::filesystem::path root_;
    static constexpr std::uintmax_t max_snapshot_bytes = 8U * 1024U * 1024U;

    // Rotation and recovery must agree on what constitutes a usable copy.
    bool read_snapshot(const std::filesystem::path& file,
                       VideoSceneList& destination,
                       VideoSceneWorkspaceState* restored_workspace) const
    {
        namespace fs = std::filesystem;
        try {
            if (!fs::exists(file)) return false;
            const auto canonical_file = fs::canonical(file);
            if (!path_is_within(canonical_file, root_) ||
                !fs::is_regular_file(canonical_file) ||
                fs::file_size(canonical_file) > max_snapshot_bytes)
                return false;
            std::ifstream input(canonical_file, std::ios::binary);
            if (!input) return false;
            VideoSceneList candidate;
            VideoSceneWorkspaceState workspace;
            std::string magic;
            unsigned version = 0U;
            if (!(input >> magic)) return false;
            if (magic == "MTBVIDEO_RECOVERY") {
                if (!(input >> version) || version != 1U ||
                    !(input >> workspace.selected_scene_id
                           >> workspace.timeline_scroll_ms
                           >> workspace.preview_position_ms
                           >> workspace.timeline_zoom)) return false;
                std::string scene_text;
                if (!(input >> std::quoted(scene_text))) return false;
                input >> std::ws;
                if (!input.eof()) return false;
                std::istringstream scene_input(scene_text);
                if (!load_video_scenes(scene_input, candidate) ||
                    !workspace.valid(candidate)) return false;
            } else {
                input.clear();
                input.seekg(0);
                if (!load_video_scenes(input, candidate)) return false;
            }
            destination = std::move(candidate);
            if (restored_workspace) *restored_workspace = workspace;
            return true;
        } catch (...) {
            return false;
        }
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

    bool save(const VideoSceneList& scenes,
              const VideoSceneWorkspaceState& workspace = {}) const
    {
        if (!ready() || !workspace.valid(scenes)) return false;
        std::ostringstream scene_data;
        if (!save_video_scenes(scene_data, scenes)) return false;
        std::ostringstream encoded;
        encoded << "MTBVIDEO_RECOVERY 1\n"
                << workspace.selected_scene_id << ' '
                << workspace.timeline_scroll_ms << ' '
                << workspace.preview_position_ms << ' '
                << workspace.timeline_zoom << '\n'
                << std::quoted(scene_data.str()) << '\n';
        if (!encoded) return false;
        const auto data = encoded.str();
        if (data.size() > max_snapshot_bytes) return false;

        namespace fs = std::filesystem;
        const auto directory = root_ / "Recovery";
        const auto destination = directory / "video_scenes.autosave";
        const auto temporary = directory / "video_scenes.autosave.tmp";
        const auto backup = directory / "video_scenes.autosave.bak";
        bool owns_temporary = false;
        try {
            fs::create_directories(directory);
            if (!fs::is_directory(fs::symlink_status(directory)) ||
                !path_is_within(fs::canonical(directory), root_) ||
                fs::symlink_status(temporary).type() != fs::file_type::not_found)
                return false;

            const auto primary_status = fs::symlink_status(destination);
            const auto backup_status = fs::symlink_status(backup);
            for (const auto& status : {primary_status, backup_status}) {
                if (status.type() != fs::file_type::not_found &&
                    !fs::is_regular_file(status)) return false;
            }

            // Following fallback recovery the primary may still be corrupt.
            // Keep the existing backup in place unless the primary can
            // actually serve as its replacement, even across store reopens.
            bool rotate = fs::is_regular_file(primary_status);
            if (rotate && fs::is_regular_file(backup_status)) {
                VideoSceneList previous;
                rotate = read_snapshot(destination, previous, nullptr);
            }

            {
                std::ofstream output(temporary, std::ios::binary |
                                                   std::ios::out |
                                                   std::ios::trunc);
                if (!output) return false;
                owns_temporary = true;
                output.write(data.data(),
                    static_cast<std::streamsize>(data.size()));
                output.close();
                if (!output) {
                    std::error_code ignored;
                    fs::remove(temporary, ignored);
                    return false;
                }
            }

            std::error_code ec;
            if (rotate) {
                fs::rename(destination, backup, ec);
                if (ec) {
                    fs::remove(temporary, ec);
                    return false;
                }
            }
            ec.clear();
            fs::rename(temporary, destination, ec);
            if (ec) {
                if (rotate) {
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
            if (owns_temporary) fs::remove(temporary, ignored);
            return false;
        }
    }

    bool restore(VideoSceneList& destination,
                 VideoSceneWorkspaceState* restored_workspace = nullptr) const
    {
        if (!ready()) return false;
        namespace fs = std::filesystem;
        const auto directory = root_ / "Recovery";
        const fs::path candidates[] = {
            directory / "video_scenes.autosave",
            directory / "video_scenes.autosave.bak"
        };
        for (const auto& file : candidates) {
            if (read_snapshot(file, destination, restored_workspace)) return true;
        }
        return false;
    }

    bool remove_snapshot() const
    {
        if (!ready()) return false;
        namespace fs = std::filesystem;
        try {
            const auto directory = snapshot_path().parent_path();
            const auto status = fs::symlink_status(directory);
            if (status.type() == fs::file_type::not_found) return true;
            if (!fs::is_directory(status) ||
                !path_is_within(fs::canonical(directory), root_)) return false;

            // Retire the fallback before the primary. Validate both entries
            // before removing either; never follow links or remove directories.
            // As with save/restore, the caller must serialize workspace access.
            const fs::path candidates[] = {
                directory / "video_scenes.autosave.bak",
                snapshot_path()
            };
            for (const auto& file : candidates) {
                const auto entry = fs::symlink_status(file);
                if (entry.type() == fs::file_type::not_found) continue;
                if (!fs::is_regular_file(entry) ||
                    !path_is_within(fs::canonical(file), root_)) return false;
            }
            for (const auto& file : candidates) fs::remove(file);
            return true;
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
    VideoSceneAutosaveDebouncer::TimePoint now,
    const VideoSceneWorkspaceState& workspace = {})
{
    if (!editor.is_dirty()) {
        debounce.saved();
        return false;
    }
    if (!debounce.due(now)) return false;
    if (!recovery.save(editor.scenes(), workspace)) return false;
    editor.mark_saved();
    debounce.saved();
    return true;
}

} // namespace mtb::media
