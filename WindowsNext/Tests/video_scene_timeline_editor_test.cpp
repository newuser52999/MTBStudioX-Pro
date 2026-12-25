#include "../Source/Core/video_scene_timeline_editor.hpp"

int main()
{
    using namespace mtb::media;
    VideoSceneList scenes;
    if (!scenes.add({1,77,0,1000,0,"Opening",""}) ||
        !scenes.add({2,77,1000,2000,1000,"Dialogue",""})) return 1;

    VideoSceneTimelineEditor editor(scenes);
    if (editor.is_dirty() || editor.revision()!=0U) return 28;
    editor.mark_saved();
    if (editor.is_dirty()) return 29;
    if (!editor.select(1) || editor.selected_scene_id() != 1 ||
        !editor.selected_scene() || editor.select(999)) return 2;

    // Scene properties are editable and participate in undo/redo.
    if (!editor.rename_scene(1,"Opening revised") ||
        scenes.find(1)->name!="Opening revised" ||
        !editor.is_dirty() || editor.revision()!=1U) return 19;
    editor.mark_saved();
    if (editor.is_dirty()) return 30;
    if (editor.rename_scene(1,"") ||
        editor.rename_scene(1,"Opening revised")) return 20;
    if (!editor.undo() || scenes.find(1)->name!="Opening" ||
        !editor.is_dirty()) return 21;
    if (!editor.redo() || scenes.find(1)->name!="Opening revised") return 22;
    if (!editor.set_scene_thumbnail(1,"Thumbnails/scene_1.png") ||
        scenes.find(1)->thumbnail_relative_path!="Thumbnails/scene_1.png")
        return 23;
    if (editor.set_scene_thumbnail(1,"../outside.png")) return 24;
    if (!editor.clear_scene_thumbnail(1) ||
        !scenes.find(1)->thumbnail_relative_path.empty()) return 25;
    if (!editor.undo() ||
        scenes.find(1)->thumbnail_relative_path!="Thumbnails/scene_1.png")
        return 26;
    if (!editor.redo() ||
        !scenes.find(1)->thumbnail_relative_path.empty()) return 27;

    if (!editor.move_scene(2,0) ||
        scenes.find(2)->timeline_start_ms != 0 ||
        scenes.find(2)->source_start_ms != 1000 ||
        !editor.can_undo()) return 3;
    if (!editor.undo() || scenes.find(2)->timeline_start_ms != 1000 ||
        editor.undo_depth() != 3U || !editor.can_redo()) return 4;   // rename and two thumbnail edits remain
    if (!editor.redo() || scenes.find(2)->timeline_start_ms != 0 ||
        editor.can_redo()) return 5;

    if (!editor.trim_scene(1,100,800) ||
        scenes.find(1)->source_start_ms != 100 ||
        scenes.find(1)->source_end_ms != 800 ||
        scenes.find(1)->timeline_start_ms != 0) return 6;
    if (editor.trim_scene(1,800,100) ||
        editor.trim_scene(1,100,800)) return 7;
    if (!editor.undo() || scenes.find(1)->source_start_ms != 0 ||
        scenes.find(1)->source_end_ms != 1000) return 8;
    if (!editor.redo() || scenes.find(1)->source_start_ms != 100)
        return 9;

    if (!scenes.set_thumbnail(1,"Thumbnails/scene_1.png") ||
        !editor.duplicate_scene(1,3,2500) ||
        editor.selected_scene_id() != 3 ||
        scenes.find(3)->source_video_asset_id != 77 ||
        scenes.find(3)->source_start_ms != 100 ||
        scenes.find(3)->source_end_ms != 800 ||
        scenes.find(3)->timeline_start_ms != 2500 ||
        !scenes.find(3)->thumbnail_relative_path.empty()) return 10;
    if (editor.duplicate_scene(1,3,3000) ||
        editor.duplicate_scene(999,4,3000)) return 11;
    if (!editor.undo() || scenes.find(3) ||
        editor.selected_scene_id() != 0) return 12;
    if (!editor.redo() || !scenes.find(3) ||
        !scenes.find(3)->thumbnail_relative_path.empty() ||
        editor.selected_scene_id() != 0) return 13;

    if (!editor.select(2) || !editor.delete_scene(2) ||
        scenes.find(2) || editor.selected_scene_id() != 0) return 14;
    if (!editor.undo() || !scenes.find(2)) return 15;
    if (!editor.redo() || scenes.find(2)) return 16;

    if (editor.delete_scene(999) || editor.move_scene(999,10) ||
        editor.trim_scene(999,0,1) || editor.undo_depth() > 100U)
        return 17;

    editor.clear_history();
    if (editor.can_undo() || editor.can_redo()) return 18;

    // Find scenes replaces a validated candidate in one undoable operation.
    VideoSceneList original;
    if (!original.add({31,77,0,1000,0,"Old","Thumbnails/old.png"}) ||
        !original.add({32,88,0,1000,1500,"Other video",""})) return 31;
    VideoSceneTimelineEditor finder(original);
    if (!finder.select(31) || !finder.rename_scene(32,"Other edited")) return 32;
    finder.mark_saved();
    auto candidate = original;
    if (!candidate.remove(31) ||
        !candidate.add({33,77,0,400,0,"New A",""}) ||
        !candidate.add({34,77,400,1000,400,"New B",""})) return 33;
    if (!finder.replace_scenes(candidate) || finder.revision()!=2U ||
        finder.undo_depth()!=2U || !finder.is_dirty() ||
        finder.selected_scene_id()!=0U || original.find(31) ||
        !original.find(33) || !original.find(34) ||
        original.find(32)->name!="Other edited") return 34;
    if (!finder.undo() || finder.revision()!=3U || !original.find(31) ||
        original.find(31)->thumbnail_relative_path!="Thumbnails/old.png" ||
        original.find(33) || original.find(34) || !finder.can_redo() ||
        finder.undo_depth()!=1U) return 35;
    // Identical input is a no-op, including when redo is available.
    if (finder.replace_scenes(original) || finder.revision()!=3U ||
        !finder.can_redo() || finder.undo_depth()!=1U) return 36;
    if (!finder.select(32) || !finder.redo() || finder.revision()!=4U ||
        finder.selected_scene_id()!=32U || !original.find(34)) return 37;
    if (!finder.undo()) return 38;
    auto changed=original;
    if (!changed.set_thumbnail(31,"Thumbnails/updated.png") ||
        !finder.replace_scenes(std::move(changed)) || finder.can_redo() ||
        original.find(31)->thumbnail_relative_path!="Thumbnails/updated.png" ||
        finder.selected_scene_id()!=32U) return 39;
    if (!finder.replace_scenes({}) || !original.scenes().empty() ||
        finder.selected_scene_id()!=0U || !finder.undo() ||
        !original.find(31) || !original.find(32)) return 40;
    // Bound history even for successive whole-list changes.
    for (unsigned i=0; i<110U; ++i) {
        auto next=original;
        if (!next.rename(31,std::to_string(i)) ||
            !finder.replace_scenes(std::move(next))) return 41;
    }
    if (finder.undo_depth()!=100U || finder.can_redo()) return 42;
    for (unsigned i=0; i<100U; ++i)
        if (!finder.undo()) return 43;
    if (finder.can_undo() || original.find(31)->name!="9") return 44;
    for (unsigned i=0; i<100U; ++i)
        if (!finder.redo()) return 45;
    if (finder.can_redo() || original.find(31)->name!="109") return 46;
    return 0;
}
