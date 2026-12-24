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
        try {
            fs::create_directories(directory);
            const auto canonical_directory = fs::canonical(directory);
            if (!path_is_within(canonical_directory, root_) ||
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
            try {
                if (!fs::exists(file)) continue;
                const auto canonical_file = fs::canonical(file);
                if (!path_is_within(canonical_file, root_) ||
                    !fs::is_regular_file(canonical_file) ||
                    fs::file_size(canonical_file) > max_snapshot_bytes)
                    continue;
                std::ifstream input(canonical_file, std::ios::binary);
                if (!input) continue;
                VideoSceneList candidate;
                VideoSceneWorkspaceState workspace;
                std::string magic;
                unsigned version = 0U;
                if (!(input >> magic)) continue;
                if (magic == "MTBVIDEO_RECOVERY") {
                    if (!(input >> version) || version != 1U ||
                        !(input >> workspace.selected_scene_id
                               >> workspace.timeline_scroll_ms
                               >> workspace.preview_position_ms
                               >> workspace.timeline_zoom)) continue;
                    std::string scene_text;
                    if (!(input >> std::quoted(scene_text))) continue;
                    input >> std::ws;
                    if (!input.eof()) continue;
                    std::istringstream scene_input(scene_text);
                    if (!load_video_scenes(scene_input, candidate) ||
                        !workspace.valid(candidate)) continue;
                } else {
                    input.clear();
                    input.seekg(0);
                    if (!load_video_scenes(input, candidate)) continue;
                }
                destination = std::move(candidate);
                if (restored_workspace) *restored_workspace = workspace;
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
