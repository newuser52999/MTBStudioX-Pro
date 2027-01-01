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
| Fight view presentation | `fight-mid.png`, `fight-ko.png` | Title, start and options menus, and the move, effect, finisher, arena, mode and opponent editors are not started. |

## ChatGPT: advanced systems (tracked, not reimplemented)
- Conquest, P+/P++/P+++, evolving bosses, phases, arenas, cinematics and endings. Classic unlocks after three distinct completed Conquest runs; Modern stays selectable.
- Programmable attacks, air moves, cancels, clashes, counters, interrupts, dodges, parries, grapples, progressive damage, transformations, supers, cinematic and environmental finishers.
- Seeded, saveable random stages, enemies, weather and events; multi-level arenas; hazards.
- Tag teams, ghost fighters, relationships, modes (arcade, story, survival, tournament, time attack, training, boss rush, endless, random), unlockables and cheats, elemental effects.
- Adaptive kernel, HM Maths 2.5, AML V10 and AI optimisation.

Integration rule: these arrive as modules behind the interfaces in INTERFACES.md. Host wiring and save I/O stay with Claude.
