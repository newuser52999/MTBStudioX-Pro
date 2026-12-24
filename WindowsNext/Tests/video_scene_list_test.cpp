#include "../Source/Core/video_scene_list.hpp"

int main()
{
    using namespace mtb::media;
    VideoSceneAnalysisResult analysis;
    analysis.complete = true;
    analysis.frames_analyzed = 5;
    analysis.boundaries = {{1000U, 0.8f}, {2500U, 0.7f}};

    VideoSceneList scenes;
    if (!scenes.build_from_analysis(42U, 4000U, analysis) ||
        scenes.scenes().size() != 3U) return 1;

    const auto first_id = scenes.scenes()[0].id;
    const auto second_id = scenes.scenes()[1].id;
    const auto third_id = scenes.scenes()[2].id;
    if (scenes.scenes()[0].source_start_ms != 0U ||
        scenes.scenes()[0].source_end_ms != 1000U ||
        scenes.scenes()[1].source_start_ms != 1000U ||
        scenes.scenes()[1].source_end_ms != 2500U ||
        scenes.scenes()[2].source_start_ms != 2500U ||
        scenes.scenes()[2].source_end_ms != 4000U ||
        scenes.scenes()[1].source_video_asset_id != 42U) return 2;

    if (!scenes.rename(second_id, "Opening dialogue") ||
        scenes.find(second_id)->name != "Opening dialogue" ||
        scenes.rename(second_id, "") ||
        scenes.rename(999U, "Missing")) return 3;

    if (!scenes.set_thumbnail(second_id, "Thumbnails/scene_02.png") ||
        scenes.find(second_id)->thumbnail_relative_path !=
            "Thumbnails/scene_02.png" ||
        scenes.set_thumbnail(second_id, "../outside.png") ||
        scenes.set_thumbnail(second_id, "C:\\outside.png")) return 4;

    if (!scenes.move(third_id, 0U) ||
        scenes.scenes()[0].id != third_id ||
        scenes.scenes()[1].id != first_id ||
        scenes.scenes()[2].id != second_id) return 5;

    if (scenes.move(first_id, 24ULL * 60ULL * 60ULL * 1000ULL) ||
        !scenes.remove(first_id) || scenes.remove(first_id) ||
        scenes.find(first_id) != nullptr) return 6;

    // Invalid analysis must not replace an existing scene list.
    const auto previous_size = scenes.scenes().size();
    auto incomplete = analysis;
    incomplete.complete = false;
    if (scenes.build_from_analysis(42U, 4000U, incomplete) ||
        scenes.scenes().size() != previous_size) return 7;

    auto bad_boundaries = analysis;
    bad_boundaries.boundaries = {{2500U, 0.5f}, {1000U, 0.5f}};
    if (scenes.build_from_analysis(42U, 4000U, bad_boundaries) ||
        scenes.scenes().size() != previous_size) return 8;

    if (!scenes.build_from_analysis(43U, 4000U, analysis) ||
        scenes.scenes().size() != 3U ||
        scenes.scenes()[0].source_video_asset_id != 43U) return 9;

    scenes.clear();
    if (!scenes.scenes().empty()) return 10;
    return 0;
}
