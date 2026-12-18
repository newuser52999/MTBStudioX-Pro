# FPS Engine: registered, with a playable test level (18 December 2026)

Branch `claude-fps/playable-level-20261218`, stacked on pull request 93.
`main` is unchanged. Nothing was deleted, no existing feature was removed.
Project format stays at version 9.

## What changed

| Area | Change |
| --- | --- |
| Engine registry | `EngineId::Fps` = 4, appended. Values 0–3 keep their meaning. `last_engine` replaces the hard-coded upper bound, and a `static_assert` keeps `engines` in value order. One local player and no stage editor yet; physics provider allowed. |
| Project files | Version 9 files may now hold engine 4. Older builds refuse such a file cleanly rather than misreading it. 5 and above are refused. |
| Input router | FPS routes one local player. |
| Core level | New `Source/Core/fps_play.hpp` is built only from the existing FPS modules: `advance_player` through a query-only grid movement provider (gravity, jumping, sliding along walls); `PlayerVitals` for health, a recharging shield, a respawn delay and spawn protection; `EquipmentInventory` for the tagger's charge; and `NpcBehavior` for four patrol drones that engage on sight and investigate where they last saw you or heard a shot. Collect three cores and reach the exit. |
| App | New `fps_play_window.hpp` draws the level in first person with GDI (one ray per two-pixel column, sprites behind a depth buffer), plus a minimap and HUD. "Play test level" opens it when the engine is FPS. Keyboard, mouse look (hold the right button) and XInput pad are supported. |
| App defect fixed | Four window-title lookups indexed a four-entry name array with the project's engine value. An FPS project would have read past the end. All engine names now come from the registry. The engine combo box, inspector and project creation use the registry too. |
| Self-test | `--window-self-test` has two new steps: create an FPS project, press Play, check that the FPS window opened (not the platformer or Survival window), let it run, check the body is still finite, close it. |
| Qt editor | `Framework::Fps` is appended before `Count`, so saved framework numbers keep their meaning. FPS projects skip 2D stage generation and the stage-object check, as Movie projects already do. A `static_assert` ties the table to the enum. |

## Tests

| Test | Result here |
| --- | --- |
| `fps_play_test` (new) | GCC 13 and clang 18, `-std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror`: pass. Also passes under GCC ASan/UBSan and C++17 with `NDEBUG`. |
| `play_input_map_test` (+6 FPS checks) | pass |
| `sim_make_engine_registry_test` (+3 FPS checks) | pass |
| `hybrid_project_persistence_test` (+5: FPS round trip, value 5 refused, open project kept) | pass |
| `window_self_test_test` (new steps in order) | pass |
| 27 suites that include the changed headers | 25 pass. `hybrid_project_files_test` exits 40 on Linux as root with or without this change, because a blocked file replace is not blocked for root. `hybrid_asset_pipeline_test` needs `windows.h`. Both run on Windows CI. |
| App shell | Compiles with MinGW-w64 13 (`-fsyntax-only -Wall -Wextra -Wshadow -Wconversion`). No warnings in new or changed lines. |

The fps_play_test checks are:
- the layout is closed, and every core, pickup, patrol point and the exit is reachable from the start
- walking, wall stops, jumping and landing
- mouse look between steps
- a drone engages and damages you after spawn protection; two tags switch it off
- a wall blocks both sight and tags, but a shot is heard and investigated
- the tagger empties and recharges from reserve
- after being taken down you respawn and keep your cores
- three cores plus the exit win the level; reset clears it
- bad time steps and teleports into walls are refused

## Windows CI (MSVC)

| Workflow | Commit | Run | Result |
| --- | --- | --- | --- |
| Full regression | `435757f` | 50227961021 | **351/351**, including `fps_play_test`. The window self-test ran the real app: "Play in an FPS Engine project opens its first-person level" ok, "close the FPS level" ok, all steps passed |
| Smoke | `843830b` | 50228610418 | 257/257 |
| Qt editor | `843830b` | 50228607959 | success |
| Fast build | `435757f` | 50227965379 | success |

One failure along the way: the Qt editor run 50227963163 on `435757f`. The
editor's self-test expected exactly 4 engines; the explorer correctly listed 5.
`843830b` compares against the registry instead. That commit changes only the
editor, so the full regression on `435757f` still covers the app and Core.

## Not done yet

- Split-screen (the roster and viewport modules exist; the window drives one player).
- Campaign and session checkpoints are not saved from this level.
- Third-person view: `fps_camera_clearance` is not used by the GDI view.
- An FPS level editor. The level is a fixed test map.
- A sound event for FPS actions (`SpecialistAudioEngine` has no FPS entry).
- Hands-on checks: `HARDWARE_CHECKS.md` section 3a.
