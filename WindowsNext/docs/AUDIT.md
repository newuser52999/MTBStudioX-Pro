# Code audit — Windows application and engine modules

Scope: Claude's areas (application interface, large engine files, stage editor,
gameplay, physics, connecting finished modules to the interface). Findings in
Codex's areas are listed at the end, untouched, for Codex to judge.

Method: every header's reachability from `Source/AppShell/main.cpp` was computed,
the whole tree was searched for unfinished markers, every portable test was built
with `-Wall -Wextra` and run, the application was cross-compiled for Windows with
warnings on, and the window's control rectangles were compared against each other.

## Fixed in this pass

- **Controls overlapping.** Five rows of controls sat on top of each other between
  the project buttons and the viewport, the status text behind them, and one button
  past the right edge under the scrollbar. Each row now has its own line.
  Verified by comparing all 181 control rectangles: no overlaps, nothing clipped.
- **Moving platforms stood still.** `StagePlay` never advanced platform paths and
  never used the bridge's passenger list, so a configured lift did not move and
  nobody standing on one was carried.
- **A broken `#include`.** `transport_economy_test.cpp` held a literal `\n` inside
  an include line, so `<limits>` was never included.
- **`InputBuffer`'s only constructor was `explicit` with a default argument**, so
  every array of buffers in the fighting input router was ill-formed enough to warn.
- **An untested failure path.** `engine_services_test` registered a provider that
  reports itself unavailable and never checked it.
- **Settings saves could lose data quietly.** Preferences, controller profiles, the
  fighter roster, animation ranges and `.mtbStage` files each wrote a temporary and
  replaced the target with every failure swallowed: nothing told the user, and a
  failed replace left a stray `.tmp` behind. They now go through
  `Source/AppShell/atomic_file.hpp`, which removes the temporary on any failure and
  reports it; `atomic_file_test` covers a failing writer, a failing replace, a
  throwing writer, a stale temporary from an earlier crash and the backup copy.

## The panel window

The design calls for sixteen panels that can be shown, hidden, detached, moved
between screens and restored on reopening. The arrangement itself now lives in
`Source/AppShell/panel_layout.hpp`, apart from any window code: visibility,
docking, detaching, one panel filling the window, saving and reopening, and
bringing a panel back when the monitor it was on has gone. `panel_layout_test`
covers all of it, including damaged files and a missing second screen.

Until every panel has a window of its own, each panel is a band of the scrolling
window (`panel_sections.hpp`): the View menu shows and hides them and closes the
gaps, "Show all", "Hide all" and "Default layout" rearrange them, and the choice
is saved beside the other settings and restored next time. Panels from the design
that have no controls yet are listed but cannot be chosen. The scene panel being
hidden also pauses the viewport's redraw.

Still to build for the design: docked regions the user can resize, floating panel
windows on a second monitor, the studio tabs along the top, and the dark theme.

## The character builder

`Source/Core/character_model.hpp` holds what a character is: its build (height in
metres and twelve measures), face, morphs, the parts that are shown, rigging
steps, levels of detail, simulation options, name and tags, with the rules that
hold between them. `character_model_test` covers those rules, the round trip and
damaged files.

`Source/AppShell/character_window.hpp` is its window, opened by **Character
builder** beside the character preview. The rows are built from the model's own
lists, so a measure or option added to the model appears in the window with no
further work. The character is saved as `Character.mtbChar` beside the project.

The window also holds the shapes that move, the rigging steps and the project's
character library: each character is a file in a `Characters` folder beside the
project, saved under its own name, and any of them can be opened again.

It also dresses the character: a slot, a piece and its material, worn or taken
off, with the hair colour; a full-body outfit replaces separate upper and lower
pieces and the other way round.

Still to come: the 3D preview with its front, side and back views, picking
pieces from imported assets rather than by name, and the animation preview.

## Open: finished modules the application never reaches

30 of 165 headers are not reachable from `main.cpp`. Most carry their own tests, so
they are built and verified but unused. The application offers four engines in its
Hybrid Engine dropdown; only Fighting has a surface, and the three others reach no
further than a sound event on a button press.

| Engine | Unused modules |
| --- | --- |
| Survival Horror | `survival_runtime`, `survival_camera`, `survival_camera_transition`, `survival_character_motion`, `survival_collision`, `survival_inventory`, `survival_motion_providers`, `survival_physics_character` |
| SIM MAKE | `sim_make_runtime`, `transport_world`, `transport_transit`, `transport_economy` |
| Platformer | `platformer_controller`, `platformer_abilities` |
| Fighting | `fighting_physics_runtime` |
| Stage and camera | `stage_transition`, `stage_camera_transition`, `parallax_camera` |
| Input | `input_mapping`, `button_gestures`, `sprite_facing` |
| Rendering | `lsr_path_reference`, `lsr_render_features`, `dx12_runtime` |
| Media and audio (Codex) | `audio_stream_player`, `wav_stream_decoder`, `dialogue_track`, `speech_generation_service`, `media_playback_router`, `libvlc_playback_provider` |

Suggested order, smallest surface first:

1. ~~`platformer_abilities` into play mode~~ — done: shield and heal with mana.
2. `stage_transition` into play mode — done for respawns: a fall or death fades
   the stage to black, puts the player back, and fades in. Handing over between
   stages and `stage_camera_transition` still wait for multi-room stages.
3. ~~`SurvivalRuntime` behind the Survival Horror engine~~ — done: with Survival
   Horror chosen, **Play test level** opens a top-down house on the engine's own
   runtime, with tank or modern controls, the inventory, a locked door and its
   key, a medkit, a stalker and a way out (`survival_play.hpp`).
4. `SimMakeRuntime` behind SIM MAKE: one city world, its timetable and treasury,
   advanced per frame, with the figures shown in a panel.
5. `fighting_physics_runtime` beside the existing fighting preview.

## Open: smaller findings

- The graphics and physics dropdowns list providers as "(not connected)": Vulkan,
  OpenGL, MTBX V1/V2/V3 and PhysX are all labels with no backend registered.
- "External capture is not connected in this build."
- `-Wmisleading-indentation` fires 16 times across the stage and physics headers
  from statements sharing a line with an `if` or `for`. Cosmetic, left alone.

## For Codex

- `wav_stream_decoder` and `audio_stream_player` are unused by the application,
  though streaming is what the timeline preview would need for long clips.
- `media_playback_router` and `libvlc_playback_provider` are unused; the video
  decoder adapter has not landed, so `TimelineViewport`'s video methods are never
  called.
- `speech_generation_service` and `dialogue_track` are unused.
