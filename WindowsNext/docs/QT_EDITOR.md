# MTBStudioX Pro Editor (Qt 6)

Owner-approved 2026-12-14 (see `CLAUDE_QT_GUI_HANDOFF.md` on
`codex/windows-integrated`). Claude owns this target, its CMake and CI.

## What it is
- `Source/Editor/`: a separate Qt 6 Widgets program, `MTBStudioX Editor.exe`,
  over the same header-only Core. The native runtime `MTBStudioX Pro.exe` is
  unchanged and does not link Qt.
- Optional: `-DMTB_BUILD_QT_EDITOR=ON`. It is OFF by default, so every existing
  target, test and workflow builds exactly as before.
- No Copilot or ChatGPT Qt source was found on any branch (checked all 18 on
  2026-12-14), so this was written from the handoff spec. The chat prototype's
  choices (framework, creation mode, input, recent projects) are all here and
  wired to real project creation.

## Shell (matches the owner's mockups, with real data only)
- Header: logo, title, editor version, and status pills for MTB LSR (DX12
  idle or live, from the World Studio viewport), MTBX Physics (the project's
  physics provider) and Hybrid Engine (Core + the number of Core engines).
- Row 1, studios: Home, Game Studio, 3D Asset Studio, Animation Studio, Movie
  Studio, Audio Studio, Clone Mode, Code Studio, AI Workspace and a green
  Build / Export. Each opens a workspace or a shared panel.
- Row 2: the ten workspaces in the required order; the current studio's
  workspaces are underlined.
- Left: Project Explorer (project, the 4 engines with the active one marked
  and switchable, the ten workspaces, data and storage counts).
- Right: Panel Manager (show/hide checkboxes, Hide All, Show All, Reset Layout,
  Repair UI, named saved layouts) above the shared AssetDatabase.
- Bottom tabs: AI Prompt Workspace, Code Studio, Output / Build Log,
  Diagnostics (live error and warning count), Backups / Recovery (restore any
  backup or autosave into the project, undoable).
- Status bar: project, engine, physics, renderer, Local-First, project size,
  free disk space.
- Icons come from the icon font built into Windows (Segoe Fluent Icons or
  Segoe MDL2 Assets), so no icon files ship.
- Not shown, because nothing real backs them yet: FPS, polygon and VRAM
  counters, Racing, Simulation, Text & Document Studio, console platforms,
  Vulkan, ray tracing.
- Character Studio has a 3D model tab: `.glb` characters import through
  Core's GLB validation and render in an orbitable shaded preview
  (`glb_mesh.cpp`, bounds-checked reader).

## Clone Mode

**Clone into this project** merges the selected parts as one undoable edit.
Existing assets, clips, dialogue and scenes keep their IDs. Incoming records
receive unused IDs and filenames on collision. Undo keeps the copied files
available for redo. The timeline option includes dialogue and video scenes.

Leave **Asset catalog and files** checked to copy dependencies. If unchecked,
referenced media must already match by ID, kind, relative path and file
contents. Stage layers and thumbnails must match at the same relative path.
Import external layer images into the source project before cloning. Missing
files, paths outside the project and failed verification stop the copy.

**Duplicate this project as...** includes unsaved changes. Choose a new
project filename. The editor switches to the duplicate after the project,
editor state and files are saved. To run the document regression test, enable
`MTB_BUILD_QT_EDITOR` and `BUILD_TESTING`, build `editor_clone_test`, then run
`ctest -R "^editor_clone_test$" --output-on-failure` in the build directory.

## Movie Studio playback
Play/Pause/Stop drive the project's Core `MediaTimelinePlayback` clock;
audio clips go through `app::TimelineAudio` and Core's `AudioMixer` (the
native runtime's path: WAV streamed, FLAC/Ogg decoded) to the default
Windows output via `AudioService` + `WindowsWasapiBackend`. Without a device
it plays silently and says so. CI runners have no sound device, so speaker
output is only checked on a real PC; the self-test checks the mixed signal.

## Rig / Skeleton
Character Studio builds a 19-bone humanoid from the body parameters and
poses bones with X/Y/Z rotation. Rigs and poses are accepted only if Core's
`characters::Skeleton` accepts them; they are stored with the editor's
character (Core's session skeletons belong to sprite-animated characters).

Motion Studio keys bone rotation channels (bone X/Y/Z, degrees) next to the
body and face channels and plays them on a Skeleton preview; every
evaluated pose is checked by Core's `Skeleton::apply_local_pose`.

## Build Studio
One "Build Project" button runs save -> check (missing asset or layer files
stop the build unless allowed) -> export -> add the native runtime (Release)
-> write a ZIP (or leave a folder) -> verify (Core reloads the exported
project; the ZIP's directory and manifest CRC match). Each step shows done,
skipped or failed with a progress bar. Windows x64 is the only target;
Linux, Steam Deck, Xbox, PlayStation, Switch and Android are listed as
planned and cannot be selected. `zip_writer.cpp` writes standard ZIPs
(deflate, no ZIP64), checked in CI with Windows' Expand-Archive.

## Flow
Home (recent projects) -> project wizard -> studio dashboard with the ten
workspaces in the required order: Character, Asset, Texture, Stage, World,
Motion, Movie, Voice, Clone Mode, Build. Shared docks: Asset Database,
Prompt Workspace, Code (editable project text, copy/paste/apply), Output.
Docks hide/restore from the View menu or the Panels checkboxes, can be
tabbed, and the layout is kept between runs (QSettings).

## Core services used (not duplicated)
| Editor feature | Core |
| --- | --- |
| Project create/save/open, backups | `HybridProjectSession`, `save_project_file`, `load_project_file` |
| Recovery | `.autosave.mtbx` every 60 s, `collect_project_recovery_candidates`, `load_first_valid_project_file` |
| Character | `CharacterModel`, `generate_character`, character document text |
| Stage | `generate_stage` (thread pool), `InteractiveStage`, `StageConfig` layers |
| Export | `save_project_file`, `stage::package_assets` |
| Movie | `MediaTimeline` add/move/split/remove |
| Voice | `DialogueTrack`, `WindowsSpeechProvider` (free SAPI voices, pool thread) |
| World | `select_engine`, `select_physics_provider`, `AiPolicy` (offline by default) |
| Native view | `Dx12Device` + `Dx12Viewport` on the widget's HWND (WARP fallback) |

Editor-only state (framework, mode, prompt, character, motion keys) is kept in
`<project>.mtbx.editor.json` next to the project. Undo/redo snapshots the whole
document per edit (QUndoStack, 200 steps).

## AI Prompt Workspace

Open a project and choose **AI Workspace**. The model menu starts on
**Offline**. **Generate** uses local keywords for body type, name, stage
preset and length. The wizard also stays offline. No API key is required.

For optional online refinement, pick a Claude model, enter a prompt and
choose **Review prompt**. The review shows exactly which model will be used.
A manual quota rule can block sending or select an explicit fallback before
the request. Its percentages are estimates you enter, with no account lookup.

Check the text, enter an Anthropic API key in the masked field and authorize
one paid request. **Send once** sends only this prompt and a fixed rewriting
instruction to Anthropic over HTTPS. Never put credentials in the prompt.
Edits clear consent. Selecting a model, opening review or pressing Ctrl+Enter
in the dock cannot send a paid request. The editor never saves the key or
payment consent. Closing a pending request cannot guarantee a refund.

Review the returned text and choose **Use suggestion** to copy it back to
the offline prompt. You can edit it before **Generate** applies it in
Character Studio or Stage Studio. Cancel leaves the project unchanged.
An error or incomplete response leaves the original prompt in the dock.
There is no automatic retry. The Windows package includes Qt Network and
the Schannel TLS backend, using the Windows trust store.

## Not done yet / honest gaps
- Racing and Simulation are shown as "planned" and refused: Core has no
  engine for them.
- The DX12 bridge creates the swap chain on the editor widget and presents
  frames; drawing the stage sprites through `CharacterPreview::stage_frame`
  is the next step. Previews currently use QPainter.
- Motion keys animate body/face parameters and bone rotations (Euler
  degrees, linear); there is no curve editor, IK or skinning of a mesh yet.

## Native runtime hand-off
"Launch native runtime" saves, then starts `MTBStudioX Pro.exe "<project>.mtbx"`;
the runtime now opens a `.mtbx` given on its command line through its normal
Open handler (`main.cpp`, command 161).

## Verification
`MTBStudioX Editor.exe --self-test <folder>` runs wizard -> project -> every
workspace's own action -> prompt -> code panel -> undo/redo -> dock layout ->
save -> autosave recovery -> reopen -> corrupt-file backup recovery -> export
-> Core reload of the export -> clone project -> planned framework refused,
writes `editor-self-test.txt` and one screenshot per workspace, and exits 0
only if every step passed. `.github/workflows/windows-qt-editor.yml` runs it
from the packaged portable folder (offscreen and on the real desktop), then
builds the Inno Setup installer, installs it per-user, runs the self-test on
the installed copy and uninstalls.

## Verification record (2026-12-14, branch `claude-physics-development`)
Qt 6.9.0 `win64_msvc2022_64` on GitHub `windows-latest`; locally also built
and self-tested on Linux with Qt 6.4.2 (Core compiled against a throwaway
WIC stub that is not in the repository).

| Commit | Windows Qt editor run | Result |
| --- | --- | --- |
| 84efe0c editor, CI, installer | 49265440082 | pass (fast build 49265439720 pass) |
| fc2e3c6 COM init, real voice in self-test, runtime `.mtbx` argument | superseded by the next push | runs cancelled |
| a7bfc44 DX12 stage drawing | 49266500242 | **fail**: Qt `slots` macro broke Core `dx12_sprite_*.hpp`; smoke 49266500263 and fast build pass |
| b8abea7 build with `QT_NO_KEYWORDS` | 49267731458 | pass |
| 7ef5aa3 compact panels, startup time in report | 49268487777 | pass (smoke 49268487724, fast build 49268486985 pass) |
| 8105e88 `--startup-check` timing | 49269457790 | pass |
| f84c82e self-test clones a stage with undo, builds the portable runtime | 49270291790 | pass (smoke 49270291803, fast build 49270291759 pass) |
| 1da7480 3D model viewport for .glb characters | with d36e21e | pass |
| d36e21e neon shell from the owner's mockups | 49288602702 | pass, 36 self-test checks; first frame 0.1 s warm (smoke 49288602615, fast build 49288602646 pass) |
| 46aacd6..0ff3698 full screen, header window buttons, window fits small screens (min 1215x918 -> ~600x540) | 49302855435 | pass after fixes; 46aacd6/86e3d62/2c1f048/f57f2ed failed the new full-screen check on the 1024x768 CI desktop, which found the minimum-size bug |
| 0b2c963 icon-only rows on narrow windows | 49304151177 | pass |
| 8283cf9, f6634ba one-click Build Project pipeline, ZIP writer | 49307480021 | pass; ZIP extracted with Expand-Archive |
| b8b9c82 Movie Studio audio via Core clock/mixer/WASAPI | 49310500124 | pass; CI has no sound device, mixed signal checked |
| abdb4ba Rig / Skeleton tab | 49312486525 | pass |
| 0b4625a DX12 view in Stage Studio | 49313533296 | pass; DX12 drew on the desktop run |
| 77f5979 bone keys in Motion Studio, blank channel fix | 49315484324 | **fail**: packaging timed out downloading licence text from gnu.org |
| d0254ec licence texts shipped with the source | 49317181896 | pass |
| 344be13 merge of codex/windows-integrated (Core audio fixes) | 49318851605 | pass (smoke 49318851625, fast build 49318851597) |

Measured on the runner: the self-test passes from the portable folder (offscreen
and on the real desktop) and from the installed copy. On the desktop the DX12
bridge draws 1 layer and 33 objects in about 2 ms of GPU time, and Voice Studio
speaks a line with a built-in Windows voice into a 92 KB WAV. The first frame
appears about 0.6 s after launch on a cold machine and about 0.13 s after that.
The very first Qt launch on a fresh machine also builds the Windows font cache
(about 3 s once). The portable folder is 32.9 MB with 20 files: Qt Core, Gui,
Svg and Widgets as DLLs, the app-local VC runtime, both executables, the
shader, the notices and the licence texts.

Artifacts per run: `MTBStudioX-Pro-Editor-x64` (portable zip and per-user
installer) and `editor-self-test-report` (reports and a screenshot of every
workspace).

## Coordination
- Copilot: no Copilot GUI branch or ZIP exists in the repository. If one
  appears, compare it with `Source/Editor/` before merging; this target stays
  Claude-owned under PARALLEL_WORK.md.
- Codex: the editor only reads Core through its public headers. New Core
  generators can be offered in the Prompt Workspace by adding a
  `handle_prompt` to the matching workspace; no Core changes are needed.
- Not yet published to Hugging Face: the full-regression workflow publishes
  only the native runtime. Adding the editor there needs the owner's approval.

## Stage Studio play test (MTBX physics)
**▶ Play test** plays the project's own stage inside Stage Studio with Core's
`stage::StagePlay`; the player moves through the MTBX `PhysicsBridge` with its
basic provider, exactly as the native Stage Play window does. The editor only
draws it (QPainter) and reads input: A/D or arrows move, Space jumps, J attack,
K shield, L heal, R restart, Esc stops. The stage is checked first with the
native app's `check_stage`; a stage with no start point is still played
(StagePlay stands the player on the leftmost ground). A failed step restarts
the stage, as in the native window. The self-test plays the generated stage:
lands, runs, jumps, lands again and restarts with no falls.

### Start points
**+ Start point** adds a place where the player starts or comes back after a
fall. The first goes where play would begin without one, the next ones beside
the newest. Drag a flag in the view to move it: while dragging, the view shows
where the player will stand, or red where there is no room, and a drop there
changes nothing. **Begin here** makes the selected one the start of the play
test (green flag). The table lists them as S1, S2, ...; **Remove** and undo work
on them too. They are saved with the project and are the same start points the
native stage editor uses. The self-test does all of this with mouse events.

**+ Ground**, **+ Door** and **+ Breakable** sit beside **+ Platform**,
**+ Hazard** and **+ Pickup**. Each adds one object in a free place near the
selected object (ground continues the stage at its right end) and selects it.
Drag an object to move it; drag the white square at the selected object's lower
right corner to resize it. The dashed outline is green where it fits and red
where the drop is refused: solid ground inside other ground, a wall, closed
door, breakable or hazard over a start point, or ground pulled from under a
start point. A refused drop changes nothing and says why; problems the stage
already had elsewhere do not block it. The rules are `place_object` and
`free_place` in `AppShell/stage_object_editor.hpp`, free of Qt.

### Building the editor on Linux to test it
With `qt6-base-dev` the editor builds and its self-test runs with
`QT_QPA_PLATFORM=offscreen`, which is much quicker than a Windows run. In a
copy of `Source`, replace `Core/image_wic.hpp` with a stub whose three functions
return false, add `integrations` beside the copy's parent folder, and configure
`Source/Editor` on its own with C++20. DX12, speech and sound stay Windows-only.

## Blueprint Studio (Stage 1)
An 11th studio, listed in the Game, 3D Asset, Animation and Movie groups
(shared by all studios, per BLUEPRINT_STUDIO_SPEC.md). It edits and runs
graphs with Core `blueprint_executor.hpp`:
- **Canvas:** drag nodes, drag from pin to pin to wire (type-checked; a data
  input or exec output keeps one wire), wheel zoom, middle/Alt or background
  drag to pan, Delete removes, right-click a node for breakpoint / value /
  delete, right-click an input to disconnect. Execution wires white, data
  wires coloured by type; held node outlined yellow, failed node red.
- **Palette (editor library, Stage 1):** On Start, On Tick, Print, Integer,
  Add, Multiply, Greater Than, Branch, Sequence, Counter.
- **Run / Pause / Resume / Step node / Step graph / Stop** drive the executor;
  On Tick graphs run at ~30 ticks/s. Output, Trace (Core debugger events) and
  Profiler (Core profiler per node) tabs.
- **Saved in the project:** `Blueprints/<name>.mtbbp` (Core graph
  serialization) plus `<name>.mtbbp.layout.json` for positions, Integer values
  and breakpoints, because Core `GraphDocument` has no node properties yet.
- Self-test: builds On Start → Print(Add(2, 3)), runs it (prints 5), holds at a
  breakpoint, steps, checks trace/profiler, refuses a missing required input
  with a clear message, saves and reopens.
