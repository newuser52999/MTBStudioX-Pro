# Claude stage work: handoff notes for Codex

Branch: `claude-physics-development`. Base: `codex/windows-integrated` at `deb264f`.
Claude now owns `Source/AppShell/main.cpp`, `CMakeLists.txt` and the workflows
(see `PARALLEL_WORK.md`).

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

### Wiring in main.cpp (done)

The stage editor now keeps its layers and camera for as long as the project is open,
with or without a preview. `Core/stage_editor_document.hpp` moves that state into the
project before the manual save, autosave and exit save, and back out after open, backup
recovery and autosave recovery. Turning the character preview on shows the kept layers.

Behaviour changes to check by hand on Windows:

- Turning the preview off and on, importing an image, or recovering the renderer no
  longer empties the stage. A new project does.
- Loading a `.mtbStage` file asks before replacing a stage that has layers.
- A layer whose image cannot be loaded keeps its slot and settings. Remove takes it out.

### Tests

- `stage_config_test`: project-relative paths, outside paths, escaping paths, bad roots.
- `hybrid_project_session_test`: `update_stage_config`, stage objects and checkpoints,
  closed sessions, and `create()` clearing stage state.
- `hybrid_project_persistence_test`: version 7 round trip of objects and checkpoints,
  version 6 files loading with an empty stage, damaged or missing stage blocks rejected
  without touching the open project. The "future version" check now uses 8.

`stage_editor_document_test` saves a project, reopens it, recovers an autosave and moves
the project folder, checking layer positions, visibility, camera and zoom each time.
It is registered in CMake and in the smoke workflow.

## Timeline pictures in the viewport

`Source/AppShell/timeline_viewport.hpp` shows timeline video and still clips in the
viewport. It implements both `MediaVideoSink` and `MediaImageSink`, so a video clip
takes the viewport over a still and the lowest clip id wins between clips of a kind.
The renderer redraws when `revision()` changes; `drift_ms()` reports timeline time
minus the shown frame's own time for alignment checks.

`TimelineMediaSource` is the seam for decoding. The application implements
`load_image` with WIC. **The video methods are still unimplemented**: a decoder
adapter should implement `open_video`, `seek_video`, `video_frame` and `close_video`
on that interface (or a class deriving from it), and the application will present
its frames without further changes. Until then video clips report failure and the
status bar says the build has no video decoder.

`mtb::RgbaImage` now lives in `Source/Core/rgba_image.hpp`, which `image_wic.hpp`
includes, so code that only moves pictures around does not pull in Windows headers.

## Stage panels and playing a project's stage

The window now lists the stage layers the project holds (with the ones the preview
could not show marked) and the stage objects and start points saved with it. The
object panel adds ground, platforms, pickups, breakables, doors and hazards into
`stage_objects()` and start points into `stage_checkpoints()`, both of which the
project file already stores.

`StagePlay::load(objects, checkpoints)` plays such a stage instead of the built-in
test level: it takes the stage extent from the objects, starts the player at the
active start point (or the first one, or the leftmost surface), opens doors whose
key has been picked up, activates any start point touched, and has no goal line.
`Play test level` uses it whenever the open project has objects.

## Window layout

The band between the project buttons and the viewport had five rows of controls
stacked on top of each other, with the status text underneath them all and the
WAV import button past the right edge where the scrollbar hid it. Each row now
has its own line, everything below the band moved down by 150 px to keep the
viewport clear, and the scroll range grew to match. No two controls overlap and
nothing reaches past the client area.

## Moving platforms in play mode

`StagePlay` now advances platform paths each step and carries the player on the
platform they are standing on, using the bridge's passenger list. The platform is
taken from `PhysicsCharacter::support_platform()`, which reports what the last
collision resolve landed on; stepping or jumping off ends the ride, and so does a
respawn. `StagePlay::carrier()` reports the platform carrying the player, and the
play window draws a lift's path behind it. Platform paths are configured with
`InteractiveStage::configure_platform` and are saved with the project; the window
has no fields for a path yet.

