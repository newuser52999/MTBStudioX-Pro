#include "../Source/Core/video_scene_persistence.hpp"

#include <sstream>
#include <string>

int main()
{
    using namespace mtb::media;
    VideoSceneList original;
    EditableVideoScene first;
    first.id = 101U;
    first.source_video_asset_id = 77U;
    first.source_start_ms = 0U;
    first.source_end_ms = 1200U;
    first.timeline_start_ms = 500U;
    first.name = "Opening scene";
    first.thumbnail_relative_path = "Thumbnails/VideoScenes/scene_101.png";
    EditableVideoScene second;
    second.id = 102U;
    second.source_video_asset_id = 77U;
    second.source_start_ms = 1200U;
    second.source_end_ms = 3000U;
    second.timeline_start_ms = 1700U;
    second.name = "Dialogue";
    if (!original.add(first) || !original.add(second)) return 1;

    std::ostringstream output;
    if (!save_video_scenes(output, original)) return 2;
    VideoSceneList restored;
    std::istringstream input(output.str());
    if (!load_video_scenes(input, restored) ||
        restored.scenes().size() != 2U) return 3;
    const auto* saved = restored.find(101U);
    if (!saved || saved->source_video_asset_id != 77U ||
        saved->source_start_ms != 0U || saved->source_end_ms != 1200U ||
        saved->timeline_start_ms != 500U ||
        saved->name != "Opening scene" ||
        saved->thumbnail_relative_path !=
            "Thumbnails/VideoScenes/scene_101.png") return 4;
    if (restored.scenes()[0].id != 101U ||
        restored.scenes()[1].id != 102U) return 5;

    // Invalid/truncated/trailing/duplicate data must not replace live state.
    const auto before = restored.scenes().size();
    std::istringstream truncated(
        "MTBVIDEO_SCENES 1\n1\n101 77 0 1200 500 \"Opening scene\" ");
    if (load_video_scenes(truncated, restored) ||
        restored.scenes().size() != before ||
        restored.find(101U) == nullptr) return 6;

    std::istringstream duplicate(
        "MTBVIDEO_SCENES 1\n2\n"
        "101 77 0 1200 0 \"One\" \"\"\n"
        "101 77 1200 3000 1200 \"Two\" \"\"\n");
    if (load_video_scenes(duplicate, restored) ||
        restored.scenes().size() != before) return 7;

    std::istringstream traversal(
        "MTBVIDEO_SCENES 1\n1\n"
        "201 77 0 1000 0 \"Unsafe\" \"../escape.png\"\n");
    if (load_video_scenes(traversal, restored) ||
        restored.scenes().size() != before) return 8;

    std::istringstream unknown_version(
        "MTBVIDEO_SCENES 2\n0\n");
    if (load_video_scenes(unknown_version, restored)) return 9;

    std::istringstream trailing(output.str() + "unexpected");
    if (load_video_scenes(trailing, restored) ||
        restored.scenes().size() != before) return 10;

    // Reverse order with tied timestamps must match incremental insertion.
    const auto batch = [](bool duplicate_last) {
        std::ostringstream stream;
        stream << "MTBVIDEO_SCENES 1\n10000\n";
        for (unsigned id = 10000; id > 0; --id) {
            stream << (duplicate_last && id == 1 ? 10000U : id)
                   << " 77 0 100 " << (id - 1U) / 4U
                   << " \"Scene\" \"\"\n";
        }
        return stream.str();
    };
    std::istringstream repeated(batch(true));
    if (load_video_scenes(repeated, restored) || restored.scenes().size() != before ||
        !restored.find(101U) || restored.find(101U)->name != first.name) return 11;
    std::istringstream full(batch(false));
    if (!load_video_scenes(full, restored) || restored.scenes().size() != 10000U)
        return 12;
    for (std::size_t i = 0; i < restored.scenes().size(); ++i) {
        if (restored.scenes()[i].id != i + 1U ||
            restored.scenes()[i].timeline_start_ms != i / 4U) return 13;
    }
    std::istringstream over("MTBVIDEO_SCENES 1\n10001\n");
    if (load_video_scenes(over, restored) || restored.scenes().size() != 10000U)
        return 14;
    std::istringstream empty("MTBVIDEO_SCENES 1\n0\n");
    if (!load_video_scenes(empty, restored) || !restored.scenes().empty()) return 15;

    return 0;
}
