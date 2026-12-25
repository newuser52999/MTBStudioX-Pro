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
    VideoSceneWorkspaceState workspace;
    workspace.selected_scene_id = 1U;
    workspace.timeline_scroll_ms = 1250U;
    workspace.preview_position_ms = 750U;
    workspace.timeline_zoom = 2.5;

    const auto start = VideoSceneAutosaveDebouncer::TimePoint{};
    if (!editor.rename_scene(1,"Opening revised") || !editor.is_dirty())
        return 4;
    request_video_scene_autosave(editor,debounce,start);
    if (poll_video_scene_autosave(editor,debounce,recovery,
            start+std::chrono::milliseconds(499)) ||
        !editor.is_dirty() || !debounce.pending()) return 5;
    if (!poll_video_scene_autosave(editor,debounce,recovery,
            start+std::chrono::milliseconds(500),workspace) ||
        editor.is_dirty() || debounce.pending()) return 6;

    VideoSceneList restored;
    VideoSceneWorkspaceState restored_workspace;
    if (!recovery.restore(restored,&restored_workspace) || restored.scenes().size()!=2 ||
        restored.find(1)->name!="Opening revised" ||
        restored.find(2)->source_start_ms!=1000 ||
        restored_workspace.selected_scene_id!=1U ||
        restored_workspace.timeline_scroll_ms!=1250U ||
        restored_workspace.preview_position_ms!=750U ||
        restored_workspace.timeline_zoom!=2.5) return 7;

    // A second committed snapshot retains a previous backup.
    if (!editor.rename_scene(2,"Dialogue revised")) return 8;
    request_video_scene_autosave(editor,debounce,start+std::chrono::seconds(2));
    if (!poll_video_scene_autosave(editor,debounce,recovery,
            start+std::chrono::milliseconds(2500),workspace)) return 9;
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

    // Another store can save after fallback. The damaged primary must
    // never displace the readable backup. Normal rotation then resumes.
    VideoSceneRecoveryStore reopened(root);
    if (!reopened.save(scenes,workspace) || !recovery.restore(restored) ||
        !restored.find(2) || restored.find(2)->name!="Dialogue revised") return 26;
    { std::ofstream bad(snapshot,std::ios::binary|std::ios::trunc);
      bad << "MTBVIDEO_RECOVERY 1\n"; }
    if (!recovery.restore(restored,&restored_workspace) ||
        !restored.find(2) || restored.find(2)->name!="Dialogue" ||
        restored_workspace.preview_position_ms!=750U) return 27;
    if (!recovery.save(scenes,workspace) || !reopened.save(restored,workspace) ||
        !fs::remove(snapshot) || !recovery.restore(restored) ||
        !restored.find(2) || restored.find(2)->name!="Dialogue revised") return 28;
    if (!recovery.save(scenes,workspace)) return 29;

    // Failed persistence must not mark the editor clean.
    VideoSceneList invalid;
    if (invalid.add({3,88,0,0,0,"Bad",""})) return 12;
    if (recovery.save(invalid,workspace)) return 13;
    auto invalid_workspace=workspace;
    invalid_workspace.selected_scene_id=999999U;
    if (recovery.save(scenes,invalid_workspace)) return 15;
    invalid_workspace=workspace;
    invalid_workspace.timeline_zoom=100.0;
    if (recovery.save(scenes,invalid_workspace)) return 16;
    invalid_workspace=workspace;
    invalid_workspace.preview_position_ms=2000U;
    if (recovery.save(scenes,invalid_workspace)) return 17;

    const auto backup = snapshot.parent_path() / "video_scenes.autosave.bak";
    if (!recovery.remove_snapshot() || fs::exists(snapshot) ||
        fs::exists(backup) || recovery.restore(restored)) return 14;
    if (!recovery.remove_snapshot()) return 18;

    // No primary must not leave a recoverable backup behind.
    if (!recovery.save(scenes,workspace) ||
        !recovery.save(scenes,workspace) || !fs::remove(snapshot) ||
        !recovery.restore(restored) || !recovery.remove_snapshot() ||
        fs::exists(backup) || recovery.restore(restored)) return 19;

    // Refuse unexpected directories without deleting either entry.
    if (!recovery.save(scenes,workspace) || !fs::create_directory(backup) ||
        recovery.save(scenes,workspace) || recovery.remove_snapshot() ||
        !fs::is_regular_file(snapshot) ||
        !fs::is_directory(backup)) return 20;
    if (!fs::remove(backup)) return 21;

    // Never follow a snapshot symlink to another file. Some Windows accounts
    // cannot create symlinks; exercise this case wherever supported.
    const auto unrelated = root / "unrelated.txt";
    { std::ofstream out(unrelated); out << "keep"; }
    fs::create_symlink(unrelated,backup,ec);
    if (!ec) {
        if (recovery.save(scenes,workspace) || recovery.remove_snapshot() ||
            !fs::is_regular_file(snapshot) ||
            !fs::is_symlink(backup) || !fs::is_regular_file(unrelated)) return 22;
        if (!fs::remove(backup)) return 23;
    }
    ec.clear();
    if (!recovery.remove_snapshot() || fs::exists(snapshot) ||
        recovery.restore(restored) || !fs::is_regular_file(unrelated)) return 24;
    // A pre-existing temporary entry belongs to another operation.
    const auto pending = snapshot.parent_path() / "video_scenes.autosave.tmp";
    { std::ofstream out(pending); out << "pending"; }
    if (recovery.save(scenes,workspace) || fs::file_size(pending)!=7 ||
        fs::exists(snapshot) || !fs::remove(pending)) return 30;
    if (!fs::remove(snapshot.parent_path()) || !recovery.remove_snapshot()) return 25;
    fs::remove_all(root,ec);
    return 0;
}
