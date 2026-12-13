# Claude stage work: handoff notes for Codex

Branch: `claude-physics-development`. Base: `codex/windows-integrated` at `deb264f`.
Claude does not edit `Source/AppShell/main.cpp`, `CMakeLists.txt` or workflows.
The wiring below is for Codex to add on the Windows integration branch.

## Step 1: stage saving in the project

### What changed in Core

- `HybridProjectSession::update_stage_config(config)`: the editor-facing way to store
  the stage in the open project. Unlike `set_stage_config`, it does not require the
  layer images to be catalog assets, because the stage editor loads images straight
  from disk. It rejects invalid configs (for example zoom outside 0.1 to 8).
- `HybridProjectSession::stage_objects()` and `stage_checkpoints()`: interactive stage
  objects (platforms, doors, hazards, pickups) and checkpoints now live in the project.
  `restore_stage_state(objects, checkpoints)` replaces both. `create()` clears them.
- Project files now save as `MTBHYBRID 7`. Version 7 adds one quoted block at the end
  holding the stage objects and checkpoints in the existing `MTB_STAGE_STATE_1` format.
  Versions 1 to 6 still load, with an empty interactive stage. Builds older than this
  change cannot open version 7 files.
- `mtb::stage::make_project_relative(editor, project_root, out)` turns layer paths inside
  the project folder into project-relative paths. Paths outside the folder stay absolute.
- `mtb::stage::resolve_project_paths(stored, project_root, out)` turns them back into
  absolute paths and rejects a relative path that would leave the project folder.

### Wiring needed in main.cpp

Today `main.cpp` keeps its own `static mtb::stage::StageConfig stage_config` and saves it
to a separate `.mtbStage` file, so the project file always saves an empty stage.

1. Before every project save (the handler that calls `hybrid_engine.save_project_file`,
   around line 822, and autosave), copy the editor stage into the project:

   ```cpp
   auto snapshot=stage_config;
   snapshot.camera_x=stage_camera.x;snapshot.camera_y=stage_camera.y;snapshot.zoom=stage_zoom;
   mtb::stage::StageConfig portable;
   const auto root=target.parent_path();   // project folder being saved to
   if(!mtb::stage::make_project_relative(snapshot,root,portable)||
      !hybrid_project_session.update_stage_config(portable)) { /* report save failure */ }
   ```

   Updating the session on each stage edit (layer add 180, edit/remove 194/195,
   stage load 197, camera buttons 182 to 188) also works and keeps autosave current.
2. After a project loads (open and autosave recovery, around lines 831 to 839),
   rebuild the editor stage from the project, the same way the stage load handler
   (197) does from a `.mtbStage` file:

   ```cpp
   mtb::stage::StageConfig resolved;
   if(mtb::stage::resolve_project_paths(hybrid_project_session.stage_config(),
        active_project_file.parent_path(),resolved)) {
     // load each non-empty resolved.layers[slot] image into stage_background,
     // set stage_slots/stage_config, then stage_camera and stage_zoom
   }
   ```
3. The separate `.mtbStage` save, load and export buttons can stay as they are. They are
   for sharing a stage on its own.

### Tests

- `stage_config_test`: project-relative paths, outside paths, escaping paths, bad roots.
- `hybrid_project_session_test`: `update_stage_config`, stage objects and checkpoints,
  closed sessions, and `create()` clearing stage state.
- `hybrid_project_persistence_test`: version 7 round trip of objects and checkpoints,
  version 6 files loading with an empty stage, damaged or missing stage blocks rejected
  without touching the open project. The "future version" check now uses 8.

No new test files, so CMake registration is unchanged.
