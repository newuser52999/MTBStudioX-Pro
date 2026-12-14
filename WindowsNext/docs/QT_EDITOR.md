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

## Prompt planning
`prompt_interpreter.hpp` is offline and deterministic: keywords choose body
type, stage preset and length; "named X" sets the character name; the seed is
a hash of the prompt. No network and no paid service. A local model can
replace it behind `PromptPlan`.

## Not done yet / honest gaps
- Racing and Simulation are shown as "planned" and refused: Core has no
  engine for them.
- The DX12 bridge creates the swap chain on the editor widget and presents
  frames; drawing the stage sprites through `CharacterPreview::stage_frame`
  is the next step. Previews currently use QPainter.
- Motion keys animate character parameters, not skeletal animation.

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
