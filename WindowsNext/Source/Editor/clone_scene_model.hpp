#pragma once
// Clone Mode video scenes, the part of the Qt panel that needs no Qt: time
// text, list rows, transactional scene edits and scene finding with an
// injected frame reader (Media Foundation on Windows, a fake in tests).
// Everything here leaves the list unchanged when it returns false, so the
// panel can wrap each call in EditorDocument::apply() for undo.

#include "../Core/rgba_image.hpp"
#include "../Core/video_scene_analysis_pipeline.hpp"
#include "../Core/video_scene_list.hpp"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>

namespace mtb::editor::clone_scenes {

inline constexpr std::uint64_t max_ms = 24ULL * 60ULL * 60ULL * 1000ULL;

// 0:04.250, 12:00.000, 1:02:03.004
inline std::string format_ms(std::uint64_t ms)
{
    const auto h = ms / 3600000ULL, m = (ms / 60000ULL) % 60ULL,
               s = (ms / 1000ULL) % 60ULL, f = ms % 1000ULL;
    char text[48];
    if (h) std::snprintf(text, sizeof text, "%llu:%02llu:%02llu.%03llu",
                         (unsigned long long)h, (unsigned long long)m,
                         (unsigned long long)s, (unsigned long long)f);
    else std::snprintf(text, sizeof text, "%llu:%02llu.%03llu",
                       (unsigned long long)m, (unsigned long long)s,
                       (unsigned long long)f);
    return text;
}

// Accepts what format_ms writes, plus "4", "4.25", "1:05", "1:02:03.5".
// Seconds and minutes after a colon must be below 60. At most 24 hours.
inline bool parse_ms(const std::string& input, std::uint64_t& out)
{
    std::string t;
    for (char c : input) if (!std::isspace(static_cast<unsigned char>(c))) t.push_back(c);
    if (t.empty() || t.size() > 20) return false;
    std::uint64_t fraction = 0;
    const auto dot = t.find('.');
    std::string whole = t.substr(0, dot);
    if (dot != std::string::npos) {
        const auto digits = t.substr(dot + 1);
        if (digits.empty() || digits.size() > 3) return false;
        for (char c : digits) if (c < '0' || c > '9') return false;
        fraction = std::stoull(digits);
        for (auto n = digits.size(); n < 3; ++n) fraction *= 10;
    }
    std::uint64_t parts[3]{};
    int count = 0;
    std::string field;
    auto take = [&](const std::string& f) {
        if (f.empty() || f.size() > 6 || count >= 3) return false;
        for (char c : f) if (c < '0' || c > '9') return false;
        parts[count++] = std::stoull(f);
        return true;
    };
    for (char c : whole) {
        if (c == ':') { if (!take(field)) return false; field.clear(); }
        else field.push_back(c);
    }
    if (!take(field)) return false;
    std::uint64_t total = 0;
    for (int i = 0; i < count; ++i) {
        if (i > 0 && parts[i] >= 60) return false;
        total = total * 60 + parts[i];
    }
    total = total * 1000 + fraction;
    if (total > max_ms) return false;
    out = total;
    return true;
}

// One list row: "Scene 2   0:04.000 to 0:09.500 (5.5 s) at 0:04.000"
inline std::string row_text(const media::EditableVideoScene& s)
{
    const auto length = s.source_end_ms - s.source_start_ms;
    char seconds[32];
    std::snprintf(seconds, sizeof seconds, "%.1f s", static_cast<double>(length) / 1000.0);
    return s.name + "   " + format_ms(s.source_start_ms) + " to " +
           format_ms(s.source_end_ms) + " (" + seconds + ") at " +
           format_ms(s.timeline_start_ms);
}

// A nonzero ID not yet used in the list.
inline std::uint64_t next_scene_id(const media::VideoSceneList& scenes)
{
    std::uint64_t id = 1;
    for (const auto& s : scenes.scenes()) if (s.id >= id && s.id != UINT64_MAX) id = s.id + 1;
    if (!scenes.find(id)) return id;
    for (id = 1; scenes.find(id); ++id) {}
    return id;
}

// Name, source in/out and timeline place in one step: all or nothing.
inline bool edit_scene(media::VideoSceneList& scenes, std::uint64_t id,
                       const std::string& name, std::uint64_t in_ms,
                       std::uint64_t out_ms, std::uint64_t at_ms)
{
    const auto* old = scenes.find(id);
    if (!old) return false;
    auto updated = *old;
    updated.name = name;
    updated.source_start_ms = in_ms;
    updated.source_end_ms = out_ms;
    updated.timeline_start_ms = at_ms;
    auto next = scenes;
    if (!next.remove(id) || !next.add(updated)) return false;
    scenes = std::move(next);
    return true;
}

// A copy placed right after the original on the timeline, named "<name> copy".
inline bool duplicate_scene(media::VideoSceneList& scenes, std::uint64_t id,
                            std::uint64_t* new_id = nullptr)
{
    const auto* old = scenes.find(id);
    if (!old) return false;
    auto copy = *old;
    copy.id = next_scene_id(scenes);
    copy.timeline_start_ms = old->timeline_start_ms + (old->source_end_ms - old->source_start_ms);
    copy.name = old->name.size() <= 123 ? old->name + " copy" : old->name;
    auto next = scenes;
    if (!next.add(copy)) return false;
    scenes = std::move(next);
    if (new_id) *new_id = copy.id;
    return true;
}

// Puts the scenes of one video from `found` in place of that video's scenes
// in `scenes`. Other videos' scenes stay where they are; the new ones keep
// their spacing and start after the last kept scene, with IDs made unique.
// All or nothing. Used again on the UI thread, because the project's list may
// have changed while the video was being read.
inline bool replace_video_scenes(media::VideoSceneList& scenes, std::uint64_t asset,
                                 const media::VideoSceneList& found)
{
    media::VideoSceneList next;
    std::uint64_t end = 0, first = UINT64_MAX;
    for (const auto& s : scenes.scenes()) {
        if (s.source_video_asset_id == asset) continue;
        if (!next.add(s)) return false;
        end = std::max(end, s.timeline_start_ms + (s.source_end_ms - s.source_start_ms));
    }
    for (const auto& s : found.scenes())
        if (s.source_video_asset_id == asset) first = std::min(first, s.timeline_start_ms);
    for (auto s : found.scenes()) {
        if (s.source_video_asset_id != asset) continue;
        if (next.find(s.id)) s.id = next_scene_id(next);
        s.timeline_start_ms = s.timeline_start_ms - first + end;
        if (!next.add(s)) return false;
    }
    scenes = std::move(next);
    return true;
}

// Sampling interval: 250 ms for short clips, coarser for long ones so the
// whole video fits in max_frames samples.
inline media::VideoFrameExtractionOptions find_options(std::uint64_t duration_ms)
{
    media::VideoFrameExtractionOptions o;
    o.duration_ms = duration_ms;
    o.max_frames = 600;
    o.interval_ms = std::max<std::uint64_t>(250, (duration_ms + o.max_frames - 1) / o.max_frames);
    return o;
}

struct FindResult {
    bool ok = false;
    std::size_t scenes = 0;
    std::uint64_t frames = 0;
    std::string problem;
};

// Reader(timestamp_ms, RgbaImage&) -> bool. Replaces the scenes of
// source_asset_id only when the whole video was read; scenes from other
// videos stay. Pure computation: safe on a worker thread with a copy of the
// list, then committed on the UI thread.
template<class Reader>
FindResult find_scenes(media::VideoSceneList& scenes, std::uint64_t source_asset_id,
                       std::uint64_t duration_ms, Reader&& reader)
{
    FindResult r;
    if (source_asset_id == 0 || duration_ms == 0 || duration_ms > max_ms) {
        r.problem = "The video has no usable length.";
        return r;
    }
    const auto result = media::analyze_video_scenes(
        find_options(duration_ms), media::VideoSceneAnalysisOptions{},
        std::forward<Reader>(reader),
        [](std::uint64_t, const mtb::RgbaImage&) { return true; });
    r.frames = result.analysis.frames_analyzed;
    if (!result.extraction.complete || !result.analysis.complete) {
        r.problem = "The video could not be read to the end.";
        return r;
    }
    media::VideoSceneList found;
    if (!found.build_from_analysis(source_asset_id, duration_ms, result.analysis)) {
        r.problem = "No scenes could be made from this video.";
        return r;
    }
    if (!replace_video_scenes(scenes, source_asset_id, found)) {
        r.problem = "The scenes do not fit in the project's scene list.";
        return r;
    }
    r.scenes = found.scenes().size();
    r.ok = true;
    return r;
}

} // namespace mtb::editor::clone_scenes
