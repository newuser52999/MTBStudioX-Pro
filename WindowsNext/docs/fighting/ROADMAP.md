# Fighting roadmap (Matthew's design)

Modern combat is the default and stays selectable. Each feature records its owner, the evidence and what is left.

## Claude: playable foundation, editor, presentation, integration

| Feature | Evidence | Gaps |
|---|---|---|
| B2: Character Studio fighter as Stage player | `--self-test` "Stage: Character Studio player ok" (Xvfb); reviews of 29a08c9/9409a4a/f8085f4 | Rig and animation are carried as a baked 2D sheet, not a live 3D rig. Standalone AppShell play still uses its own atlas. |
| B4: one fixed-step match shared by app and editor | `step_match_parts`, called by AppShell `main.cpp` and the editor; review: 10.7M random steps identical to the old inline loop | The main.cpp change is not compiled on Windows here (no MSVC); it is unverified until Windows CI. AppShell now guards on pad bit 0x4000 (XInput X / SDL west), which is also `interact` in the hybrid router, with no UI text yet. |
| Two local players, keyboard | FightView: P1 A/D/W/S/F/G, P2 arrows/K/L | Controllers: the AppShell uses XInput pads; the editor fight view has no gamepad input yet. |
| CPU opponent, levels 0-3 | `CpuOpponent`, test section 5; review: L1<L2<L3 strength is monotonic | Simple approach/attack/guard; decisions hold for 120 ms. L0 vs L0 never ends (no round timer). |
| Movement, attacks (jab, special), guard, hit, health, K.O., rematch | self-test "fight test ok"; `fighting_match_step_test` | No combos beyond the existing command buffer, no hit reactions or knockdown animation (only the knockback slide), no round count. |
| Replay: resolved inputs, seed, versions, per-step hashes | `fighting_replay` 1; identical twice; reopened project replays | Windows host comparison runs only once Windows CI builds the test. |
| Rounds: timer, best of three, draws, rematch | `fighting_bout` + `Tests/fighting_bout_test`; self-test "fight test ok" | Round timer options 30/60/99/none; best of 1/3/5. |
| Hit reactions, knockdowns, recovery | `Reaction` Hitstun/Down/Rising; fight view draws recoil, lying down and rising from the 2D sheet | No dedicated hit or knockdown frames in the Character Studio sheet (it reuses run-cycle cells and rotates the sprite). A guarded hit gives a short block stun (hitstun / 3), never a knockdown. |
| Menus, character and arena select, HUD, pause | FightView screens; `fight-*.png` | Three procedural arenas; the roster is the Character Studio fighter plus Explorer. |
| Controller support and remapping | Keyboard remap in the Controls screen (saved); controller state per player, remappable bits saved | Real controllers need `-DMTB_ENABLE_SDL3=ON` (now wired for the editor and standalone as well as AppShell). SDL3 isn't installed here, so that build, and controller hardware, are untested; until then only the keyboard works for a real player. |
| Standalone game | `--play-fight` from an exported project; `--play-fight-check` passes on the export | AppShell (Windows) standalone still uses its own sprite atlas, not the Character Studio sheet. |
| B5 replay movies | `--fight-movie-check`; Stage Studio "Export replay movie" button (verified, added to Movie Studio as a take) | 23.976/24/29.97/30/60 fps checked with exact timestamps, every frame compared with its source, hit-sound sync and re-render identity. Known limit: a swap of two near-identical neighbouring frames is not detectable by PSNR (frames reach the encoder strictly in order). Hit sounds play at the hit time; the frame that shows the hit can be up to one frame later. |
| 64-layer arena (Ember Gorge, original) | `--arena-check` (save and reopen keeps all 64 slots and file hashes; no uncovered pixel at camera -480...480 at 1080p and 4K; culled drawing identical to drawing every layer; outline contrast 97.4% of points at 3:1 or better); self-test "Stage: 64-layer arena ok" (button, undo, second press makes a new folder) | Layer art is authored at 1920 x 1080 logical and composited at that size, then scaled once to the view: at 4K the arena is upscaled, not 4K art. Software drawing on the 2-core cloud box: 1080p median 11.5 ms, 4K 27.8 ms (over the 8.33 ms budget); GPU compositing (textured quads) is not built yet, and Radeon/Windows is unmeasured. Layer paths are absolute (the existing Stage format). Fighters get a light rim only on this arena. |
| Fight view presentation | `fight-mid.png`, `fight-ko.png` | Title, start and options menus, and the move, effect, finisher, arena, mode and opponent editors are not started. |

## ChatGPT: advanced systems (tracked, not reimplemented)
- Conquest, P+/P++/P+++, evolving bosses, phases, arenas, cinematics and endings. Classic unlocks after three distinct completed Conquest runs; Modern stays selectable.
- Programmable attacks, air moves, cancels, clashes, counters, interrupts, dodges, parries, grapples, progressive damage, transformations, supers, cinematic and environmental finishers.
- Seeded, saveable random stages, enemies, weather and events; multi-level arenas; hazards.
- Tag teams, ghost fighters, relationships, modes (arcade, story, survival, tournament, time attack, training, boss rush, endless, random), unlockables and cheats, elemental effects.
- Adaptive kernel, HM Maths 2.5, AML V10 and AI optimisation.

Integration rule: these arrive as modules behind the interfaces in INTERFACES.md. Host wiring and save I/O stay with Claude.
