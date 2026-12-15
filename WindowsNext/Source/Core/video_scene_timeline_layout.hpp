#pragma once

#include "video_scene_list.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

namespace mtb::media {

struct VideoTimelineViewport {
    double origin_x = 0.0;
    double origin_y = 0.0;
    double pixels_per_second = 80.0;
    double horizontal_scroll_ms = 0.0;
    double row_height = 64.0;
    double row_gap = 8.0;
};

struct VideoTimelineSceneRect {
    std::uint64_t scene_id = 0;
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;
};

class VideoSceneTimelineLayout final {
    static bool valid_viewport(const VideoTimelineViewport& view) noexcept
    {
        return std::isfinite(view.origin_x) && std::isfinite(view.origin_y) &&
            std::isfinite(view.pixels_per_second) &&
            std::isfinite(view.horizontal_scroll_ms) &&
            std::isfinite(view.row_height) && std::isfinite(view.row_gap) &&
            view.pixels_per_second > 0.0 &&
            view.pixels_per_second <= 100000.0 &&
            view.horizontal_scroll_ms >= 0.0 &&
            view.row_height > 0.0 && view.row_height <= 4096.0 &&
            view.row_gap >= 0.0 && view.row_gap <= 4096.0;
    }

public:
    static double time_at_x(double x, const VideoTimelineViewport& view) noexcept
    {
        if (!valid_viewport(view) || !std::isfinite(x)) return 0.0;
        const auto time = view.horizontal_scroll_ms +
            ((x - view.origin_x) * 1000.0 / view.pixels_per_second);
        return std::max(0.0, std::min(time, 86400000.0));
    }

    static double x_at_time(std::uint64_t time_ms,
                            const VideoTimelineViewport& view) noexcept
    {
        if (!valid_viewport(view)) return view.origin_x;
        return view.origin_x +
            (static_cast<double>(time_ms) - view.horizontal_scroll_ms) *
            view.pixels_per_second / 1000.0;
    }

    static std::vector<VideoTimelineSceneRect> build(
        const VideoSceneList& scenes, const VideoTimelineViewport& view)
    {
        std::vector<VideoTimelineSceneRect> result;
        if (!valid_viewport(view)) return result;
        result.reserve(scenes.scenes().size());
        double row = 0.0;
        for (const auto& scene : scenes.scenes()) {
            const auto duration =
                scene.source_end_ms - scene.source_start_ms;
            const auto x = x_at_time(scene.timeline_start_ms, view);
            const auto width = static_cast<double>(duration) *
                view.pixels_per_second / 1000.0;
            const auto y = view.origin_y +
                row * (view.row_height + view.row_gap);
            if (std::isfinite(x) && std::isfinite(width) &&
                std::isfinite(y) && width > 0.0 &&
                width <= static_cast<double>(
                    std::numeric_limits<std::uint32_t>::max())) {
                result.push_back({scene.id, x, y, width, view.row_height});
            }
            row += 1.0;
        }
        return result;
    }

    static std::uint64_t hit_test(
        const std::vector<VideoTimelineSceneRect>& rectangles,
        double x, double y) noexcept
    {
        if (!std::isfinite(x) || !std::isfinite(y)) return 0U;
        for (auto it = rectangles.rbegin(); it != rectangles.rend(); ++it) {
            if (x >= it->x && x < it->x + it->width &&
                y >= it->y && y < it->y + it->height)
                return it->scene_id;
        }
        return 0U;
    }
};

} // namespace mtb::media
