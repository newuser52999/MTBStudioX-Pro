#pragma once

#include "video_scene_list.hpp"

#include <cstddef>
#include <cstdint>
#include <iomanip>
#include <istream>
#include <ostream>
#include <string>
#include <utility>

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
// leaves destination unchanged. VideoSceneList::add enforces scene/path bounds.
inline bool load_video_scenes(std::istream& in, VideoSceneList& destination)
{
    std::string magic;
    unsigned version = 0;
    std::size_t count = 0;
    if (!(in >> magic >> version) || magic != "MTBVIDEO_SCENES" ||
        version != 1U || !(in >> count) || count > 10000U) return false;

    VideoSceneList candidate;
    for (std::size_t i = 0; i < count; ++i) {
        EditableVideoScene scene;
        if (!(in >> scene.id >> scene.source_video_asset_id >>
              scene.source_start_ms >> scene.source_end_ms >>
              scene.timeline_start_ms >> std::quoted(scene.name) >>
              std::quoted(scene.thumbnail_relative_path))) return false;
        if (!candidate.add(scene)) return false;
    }
    in >> std::ws;
    if (!in.eof()) return false;
    destination = std::move(candidate);
    return true;
}

} // namespace mtb::media
