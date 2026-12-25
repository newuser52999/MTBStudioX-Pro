#pragma once

#include "video_scene_list.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <istream>
#include <ostream>
#include <string>
#include <utility>
#include <vector>

namespace mtb::media {

inline bool save_video_scenes(std::ostream& out,
                              const VideoSceneList& scene_list)
{
    const auto& scenes = scene_list.scenes();
    if (scenes.size() > 10000U) return false;
    out << "MTBVIDEO_SCENES 1\n" << scenes.size() << '\n';
    for (const auto& scene : scenes) {
        if (!scene.id || !scene.source_video_asset_id ||
            scene.source_start_ms >= scene.source_end_ms ||
            scene.name.empty() || scene.name.size() > 128U ||
            scene.thumbnail_relative_path.size() > 512U) return false;
        out << scene.id << ' ' << scene.source_video_asset_id << ' '
            << scene.source_start_ms << ' ' << scene.source_end_ms << ' '
            << scene.timeline_start_ms << ' '
            << std::quoted(scene.name) << ' '
            << std::quoted(scene.thumbnail_relative_path) << '\n';
        if (!out) return false;
    }
    return static_cast<bool>(out);
}

// Transactional load: malformed, oversized, duplicate, or trailing data
// leaves destination unchanged. Reuse the scene and path checks from add().
inline bool load_video_scenes(std::istream& in, VideoSceneList& destination)
{
    std::string magic;
    unsigned version = 0;
    std::size_t count = 0;
    if (!(in >> magic >> version) || magic != "MTBVIDEO_SCENES" ||
        version != 1U || !(in >> count) || count > VideoSceneList::max_scenes) return false;

    // Avoid a full ID scan and vector insertion per scene. The temporary
    // index uses at most 10,000 IDs and is released after validation.
    VideoSceneList candidate;
    auto& rows = candidate.scenes_;
    rows.reserve(count);
    std::vector<std::uint64_t> ids;
    ids.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        EditableVideoScene scene;
        if (!(in >> scene.id >> scene.source_video_asset_id >>
              scene.source_start_ms >> scene.source_end_ms >>
              scene.timeline_start_ms >> std::quoted(scene.name) >>
              std::quoted(scene.thumbnail_relative_path))) return false;
        if (!VideoSceneList::valid(scene)) return false;
        ids.push_back(scene.id);
        rows.push_back(std::move(scene));
    }
    in >> std::ws;
    if (!in.eof()) return false;
    std::sort(ids.begin(), ids.end());
    if (std::adjacent_find(ids.begin(), ids.end()) != ids.end()) return false;
    if (!std::is_sorted(rows.begin(), rows.end(), VideoSceneList::earlier))
        std::sort(rows.begin(), rows.end(), VideoSceneList::earlier);
    destination = std::move(candidate);
    return true;
}

} // namespace mtb::media
