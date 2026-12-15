#include "../Source/Core/video_scene_autosave.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

int main()
{
    namespace fs = std::filesystem;
    using namespace mtb::media;
    const auto root = fs::temp_directory_path() /
        "mtb_video_scene_autosave_test";
    std::error_code ec;
    fs::remove_all(root, ec);
    fs::create_directories(root, ec);
    if (ec) return 1;

    VideoSceneList scenes;
    if (!scenes.add({1,77,0,1000,0,"Opening",""}) ||
        !scenes.add({2,77,1000,2000,1000,"Dialogue",""})) return 2;
    VideoSceneTimelineEditor editor(scenes);
    editor.mark_saved();
    VideoSceneAutosaveDebouncer debounce(std::chrono::milliseconds(500));
    VideoSceneRecoveryStore recovery(root);
    if (!recovery.ready()) return 3;

    const auto start = VideoSceneAutosaveDebouncer::TimePoint{};
    if (!editor.rename_scene(1,"Opening revised") || !editor.is_dirty())
        return 4;
    request_video_scene_autosave(editor,debounce,start);
    if (poll_video_scene_autosave(editor,debounce,recovery,
            start+std::chrono::milliseconds(499)) ||
        !editor.is_dirty() || !debounce.pending()) return 5;
    if (!poll_video_scene_autosave(editor,debounce,recovery,
            start+std::chrono::milliseconds(500)) ||
        editor.is_dirty() || debounce.pending()) return 6;

    VideoSceneList restored;
    if (!recovery.restore(restored) || restored.scenes().size()!=2 ||
        restored.find(1)->name!="Opening revised" ||
        restored.find(2)->source_start_ms!=1000) return 7;

    // A second committed snapshot retains a previous backup.
    if (!editor.rename_scene(2,"Dialogue revised")) return 8;
    request_video_scene_autosave(editor,debounce,start+std::chrono::seconds(2));
    if (!poll_video_scene_autosave(editor,debounce,recovery,
            start+std::chrono::milliseconds(2500))) return 9;
    if (!recovery.restore(restored) ||
        restored.find(2)->name!="Dialogue revised") return 10;

    // Corrupt recovery data must not replace the caller's current scene list.
    const auto snapshot = recovery.snapshot_path();
    { std::ofstream bad(snapshot,std::ios::binary|std::ios::trunc);
      bad << "corrupt snapshot"; }
    const auto previous_count=restored.scenes().size();
    if (!recovery.restore(restored) || restored.scenes().size()!=previous_count ||
        restored.find(1)->name!="Opening revised" ||
        restored.find(2)->name!="Dialogue") return 11;

    // Failed persistence must not mark the editor clean.
    VideoSceneList invalid;
    if (invalid.add({3,88,0,0,0,"Bad",""})) return 12;
    if (recovery.save(invalid)) return 13;

    if (!recovery.remove_snapshot() || fs::exists(snapshot)) return 14;
    fs::remove_all(root,ec);
    return 0;
}
