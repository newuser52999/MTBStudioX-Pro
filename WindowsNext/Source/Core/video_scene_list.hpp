#pragma once

#include "video_scene_change_detector.hpp"

#include <algorithm>
#include <cstdint>
#include <iosfwd>
#include <string>
#include <utility>
#include <vector>

namespace mtb::media {

struct EditableVideoScene {
    std::uint64_t id = 0;
    std::uint64_t source_video_asset_id = 0;
    std::uint64_t source_start_ms = 0;
    std::uint64_t source_end_ms = 0;
    std::uint64_t timeline_start_ms = 0;
    std::string name;
    std::string thumbnail_relative_path;
};

class VideoSceneList final {
    static constexpr std::size_t max_scenes = 10000U;
    static constexpr std::uint64_t max_duration_ms =
        24ULL * 60ULL * 60ULL * 1000ULL;
    std::vector<EditableVideoScene> scenes_;

    static bool safe_thumbnail_path(const std::string& path)
    {
        if (path.empty() || path.size() > 512U ||
            path.front() == '/' || path.front() == '\\' ||
            path.find(':') != std::string::npos) return false;
        std::string segment;
        for (const auto ch : path) {
            if (ch == '/' || ch == '\\') {
                if (segment.empty() || segment == "." || segment == "..")
                    return false;
                segment.clear();
            } else {
                if (static_cast<unsigned char>(ch) < 32U) return false;
                segment.push_back(ch);
            }
        }
        return !segment.empty() && segment != "." && segment != "..";
    }

    static bool valid(const EditableVideoScene& scene)
    {
        return scene.id != 0U && scene.source_video_asset_id != 0U &&
            scene.source_start_ms < scene.source_end_ms &&
            scene.source_end_ms <= max_duration_ms &&
            scene.timeline_start_ms <= max_duration_ms -
                (scene.source_end_ms - scene.source_start_ms) &&
            !scene.name.empty() && scene.name.size() <= 128U &&
            (scene.thumbnail_relative_path.empty() ||
             safe_thumbnail_path(scene.thumbnail_relative_path));
    }

    // The transactional loader validates a bounded batch before publishing.
    friend bool load_video_scenes(std::istream&, VideoSceneList&);

    static bool earlier(const EditableVideoScene& a,
                        const EditableVideoScene& b) noexcept
    {
        if (a.timeline_start_ms != b.timeline_start_ms)
            return a.timeline_start_ms < b.timeline_start_ms;
        return a.id < b.id;
    }

    void insert_ordered(EditableVideoScene scene)
    {
        const auto position = std::lower_bound(
            scenes_.begin(), scenes_.end(), scene, earlier);
        scenes_.insert(position, std::move(scene));
    }

public:
    const std::vector<EditableVideoScene>& scenes() const noexcept
    { return scenes_; }

    const EditableVideoScene* find(std::uint64_t id) const noexcept
    {
        for (const auto& scene : scenes_)
            if (scene.id == id) return &scene;
        return nullptr;
    }

    bool add(const EditableVideoScene& scene)
    {
        if (scenes_.size() >= max_scenes || !valid(scene) ||
            find(scene.id)) return false;
        insert_ordered(scene);
        return true;
    }

    bool rename(std::uint64_t id, const std::string& name)
    {
        if (name.empty() || name.size() > 128U) return false;
        for (auto& scene : scenes_) {
            if (scene.id == id) {
                scene.name = name;
                return true;
            }
        }
        return false;
    }

    bool move(std::uint64_t id, std::uint64_t timeline_start_ms)
    {
        for (auto it = scenes_.begin(); it != scenes_.end(); ++it) {
            if (it->id != id) continue;
            auto candidate = *it;
            candidate.timeline_start_ms = timeline_start_ms;
            if (!valid(candidate)) return false;
            scenes_.erase(it);
            insert_ordered(std::move(candidate));
            return true;
        }
        return false;
    }

    bool trim_source(std::uint64_t id, std::uint64_t source_start_ms,
                     std::uint64_t source_end_ms)
    {
        if (source_start_ms >= source_end_ms ||
            source_end_ms > max_duration_ms) return false;
        for (auto it = scenes_.begin(); it != scenes_.end(); ++it) {
            if (it->id != id) continue;
            auto candidate = *it;
            candidate.source_start_ms = source_start_ms;
            candidate.source_end_ms = source_end_ms;
            if (!valid(candidate)) return false;
            *it = std::move(candidate);
            return true;
        }
        return false;
    }

    bool duplicate(std::uint64_t source_id, std::uint64_t new_id,
                   std::uint64_t timeline_start_ms)
    {
        if (!new_id || find(new_id) || scenes_.size() >= max_scenes)
            return false;
        const auto* original = find(source_id);
        if (!original) return false;
        auto copy = *original;
        copy.id = new_id;
        copy.timeline_start_ms = timeline_start_ms;
        // A duplicate must not share a deletable thumbnail file with its source.
        copy.thumbnail_relative_path.clear();
        if (!valid(copy)) return false;
        insert_ordered(std::move(copy));
        return true;
    }

    bool set_thumbnail(std::uint64_t id, const std::string& relative_path)
    {
        if (!safe_thumbnail_path(relative_path)) return false;
        for (auto& scene : scenes_) {
            if (scene.id == id) {
                scene.thumbnail_relative_path = relative_path;
                return true;
            }
        }
        return false;
    }

    bool clear_thumbnail(std::uint64_t id)
    {
        for (auto& scene : scenes_) {
            if (scene.id == id) {
                scene.thumbnail_relative_path.clear();
                return true;
            }
        }
        return false;
    }

    bool remove(std::uint64_t id)
    {
        const auto it = std::find_if(
            scenes_.begin(), scenes_.end(),
            [id](const auto& scene) { return scene.id == id; });
        if (it == scenes_.end()) return false;
        scenes_.erase(it);
        return true;
    }

    void clear() noexcept { scenes_.clear(); }

    // Build stable scene IDs from the source asset and cut sequence. IDs are
    // deterministic within the source; collisions are checked before commit.
    bool build_from_analysis(std::uint64_t source_asset_id,
                             std::uint64_t duration_ms,
                             const VideoSceneAnalysisResult& analysis)
    {
        if (source_asset_id == 0U || duration_ms == 0U ||
            duration_ms > max_duration_ms || !analysis.complete ||
            analysis.frames_analyzed == 0U ||
            analysis.boundaries.size() + 1U > max_scenes) return false;

        std::vector<std::uint64_t> cuts;
        cuts.reserve(analysis.boundaries.size() + 2U);
        cuts.push_back(0U);
        std::uint64_t previous = 0U;
        for (const auto& boundary : analysis.boundaries) {
            if (boundary.timestamp_ms <= previous ||
                boundary.timestamp_ms >= duration_ms) return false;
            cuts.push_back(boundary.timestamp_ms);
            previous = boundary.timestamp_ms;
        }
        cuts.push_back(duration_ms);

        std::vector<EditableVideoScene> next;
        next.reserve(cuts.size() - 1U);
        for (std::size_t i = 0; i + 1U < cuts.size(); ++i) {
            const auto id = (source_asset_id * 0x9E3779B185EBCA87ULL) ^
                (static_cast<std::uint64_t>(i) + 1ULL);
            if (id == 0U || std::any_of(next.begin(), next.end(),
                [id](const auto& scene) { return scene.id == id; })) return false;
            EditableVideoScene scene;
            scene.id = id;
            scene.source_video_asset_id = source_asset_id;
            scene.source_start_ms = cuts[i];
            scene.source_end_ms = cuts[i + 1U];
            scene.timeline_start_ms = cuts[i];
            scene.name = "Scene " + std::to_string(i + 1U);
            next.push_back(std::move(scene));
        }
        scenes_ = std::move(next);
        return true;
    }
};

} // namespace mtb::media
