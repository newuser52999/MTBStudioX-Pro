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
| 64-layer arena (Ember Gorge, original) | `--arena-check`: 64 slots and file hashes survive save/reopen; no uncovered pixel in 65 views (window 400-640 units); culled drawing identical to drawing every layer, also on 201 adversarial layer sets; fighters locked to the floor (drift < 1e-11 px); oversized layers skipped before decoding (768 MiB budget); "stage" replays refused without layers; the rim against the arena reaches 3:1 at 92.5% of outline points (the fighters' own outline alone: 14.5%, which is why the rim exists). Self-test "Stage: 64-layer arena ok". | Camera follows and zooms (window 400-640 units) about the floor line. Layer art is 1920 x 1080 logical, so 4K is upscaled. Software drawing on the 2-core cloud box: 1080p median 26.0 ms, 4K 42.7 ms (over 8.33 ms; the zoomed full-view scale costs most); GPU compositing is not built; Radeon/Windows unmeasured. |
| Fighter portraits | `Assets/Fighters/<id>/fighter.json` ("MTB fighter 1") + portrait; Stage Studio "Add fighter portrait…", `--add-fighter`; self-test "Stage: fighter portraits ok" (select screen, stand-in label, duplicate id, broken entry ignored, export) | Fighters added this way fight with the Explorer sheet ("model in progress") until their 3D model exists. Menu text is not scaled for 4K. |
| Fight view presentation | `fight-mid.png`, `fight-ko.png` | Title, start and options menus, and the move, effect, finisher, arena, mode and opponent editors are not started. |
| 120 fps presentation (100 Hz simulation) | `--play-fight-check`: same play through the real-time clock at 60 and 120 Hz gives identical steps and per-step hashes (blending on or off); at 120 Hz walking frames repeating the last drawn position: 0 of 930 blended vs 151 of 930 unblended; blended draw stays within the last step; sabotage (half-step blend) caught | Drawing only (fighters + arena camera); at most 10 ms display lag. Sprite cell choice still follows the real step. 64-layer stage paint is still 26 / 43 ms at 1080p / 4K in software, so real 120 fps needs GPU compositing (not built). |
| Character Studio tartan outfit | `--creator-test`: tiles on 128 px, own pattern, selectable + undo | Original sett; not a registered tartan. |

## ChatGPT: advanced systems (tracked, not reimplemented)
- Conquest, P+/P++/P+++, evolving bosses, phases, arenas, cinematics and endings. Classic unlocks after three distinct completed Conquest runs; Modern stays selectable.
- Programmable attacks, air moves, cancels, clashes, counters, interrupts, dodges, parries, grapples, progressive damage, transformations, supers, cinematic and environmental finishers.
- Seeded, saveable random stages, enemies, weather and events; multi-level arenas; hazards.
- Tag teams, ghost fighters, relationships, modes (arcade, story, survival, tournament, time attack, training, boss rush, endless, random), unlockables and cheats, elemental effects.
- Adaptive kernel, HM Maths 2.5, AML V10 and AI optimisation.

Integration rule: these arrive as modules behind the interfaces in INTERFACES.md. Host wiring and save I/O stay with Claude.
