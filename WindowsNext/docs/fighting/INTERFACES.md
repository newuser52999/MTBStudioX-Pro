# Fighting interfaces (versioned)

Claude owns host wiring and save I/O; ChatGPT owns advanced rule logic. Reuse these interfaces, and add fields only with a version bump.

| Interface | Version | Where | Status |
|---|---|---|---|
| Tick input | `fighting_match_step` 1 | `Source/Core/fighting_match_step.hpp` | Live. Each step takes two `input::GamepadState`: `lx` walks (screen +1 = right). Buttons are screen-relative `preview_buttons` (up 0x1, down 0x2, back/left 0x4, forward/right 0x8, attack 0x1000, guard 0x4000). |
| Fixed step | `fighting_match_step` 1 | `step_match` / `step_match_parts` | Live. 10 ms steps. AppShell (`main.cpp`) and the editor fight view both call it. |
| Match config | `fighting_match_step` 1 | `MatchConfig`, `valid_config` | Live: arena 640, walk 180, dt 0.01, reach 60, damage 100, hp 1000, team Solo/Trio/Six. `verify_replay` returns -2 for a config that cannot start. |
| State hash | `fighting_match_step` 1 | `match_hash` | Live. FNV-1a over frame, steps, positions, round state, active slot, hp, guard, attacking and knockback speed. |
| CPU opponent | `fighting_match_step` 1 | `CpuOpponent{seed, level 0-3}` | Live, deterministic. |
| Guard | — | `MatchRuntime::set_blocking` | Live. Uses `Health::blocking` (damage / 4). |
| Bout | `fighting_bout` 1 | `Source/Core/fighting_bout.hpp` | Live. `BoutRules` cover the round timer, best-of-N, max rounds, intro/outro, hitstun, knockdown threshold, down and rise. `step_bout`, `bout_hash`. Draws on equal health at time out; a drawn bout after max rounds. Reactions neutralise input. |
| Replay snapshot | `fighting_replay` 3 (reads 1 and 2) | `Source/Core/fighting_replay.hpp` | Live. Text form: a header with config, seed, CPU levels and versions, then one line per step with both pads (lx, buttons, connected) and the state hash. v3 adds bout rules and fighter and arena IDs `[A-Za-z0-9_-]{1,32}`; single rounds are still written as v2. Portable hex-float writer (same bytes on every host). Strict parser, at most 2^20 steps; CR before LF is ignored. |
| Replay save I/O | editor | `Assets/Replays/round-<sha12>.mtbreplay`; project state `lastReplay` {file, sha256, steps, final, winner, format, step} | Live in the editor. Files are never overwritten. |
| Fight settings | editor | project state `fight` {p1, p2, arena, cpu, seconds, need, controls{p1,p2,pad1,pad2}} | Live. Saved on change and restored in the editor and standalone. |
| Arena stage layers | Stage `StageConfig` (64 slots) | `FightView::set_stage_layers`, arena id `stage`; `Editor/fight_arena.hpp` | Live. The fight uses the project's Stage Studio layers through Core `stage::Background` (depth 0 still, 1 tracks the camera); camera = clamp((fighters' midpoint - 320) x 1.5, +/-480) in the 1920 x 1080 logical space. Presentation only: no effect on simulation, hashes or replays (replays store the arena id). Stage triggers and hazards are ChatGPT's and not wired yet. |
| Standalone play | editor binary | `--play-fight <project.mtbx>`, `--play-fight-check <project> <folder>` | Live on Linux. Export copies `Assets/Player` and `Assets/Replays`. SDL3 controllers only in builds with `MTB_ENABLE_SDL3`. |
| Fighter ID | editor | project state `stagePlayer` {source, name, signature, inputs, revision, sheet, sha256} | Live for Character Studio fighter 1. Fighter 2 is the built-in Explorer. |
| Move data | — | `Move{id, startup/active/recovery…, damage}` via `MatchRuntime::add_move`, commands via `add_command` | Preview jab and special only. An editable move-data file format is pending (Claude: editor and save I/O). |
| Stage seed | editor | the Stage Studio generator seed; fight seed = generator seed + 1 | Live, recorded in the replay header. |
| Combat events | — | `MatchRuntime::last_hit(team)` → `HitReport{landed, knocked_out, damage}` | Live per step. No event log format yet (pending; ChatGPT's rules will extend it). |
| Saved progression | — | none | Pending (Conquest, unlocks: ChatGPT). Use fixtures only in tests until the modules arrive. |

Determinism: build the Core simulation without FMA contraction. `cmake/MtbNoFpContract.cmake` picks the flag for the test, the editor and AppShell: `-ffp-contract=off` for GCC and Clang, `/clang:-ffp-contract=off` for clang-cl (which ignores the plain spelling, and whose `/fp:precise` contracts), and nothing for MSVC, whose `/fp:precise` does not contract. Never add `/fp:contract` or `/fp:fast`. An `-march=haswell` build without the flag diverges at step 204.

Fixtures:
- `Tests/fixtures/fighting/round-v2.mtbreplay` (`-text` in `.gitattributes`): a 717-step round recorded by the Linux editor (Kestrel vs Explorer at CPU level 2).
- `Tests/fighting_match_step_test.cpp` replays it on every host and compares the hash after each step. A host whose maths differs fails at the first step that differs.

## Presentation clock (FightView, v1)
- `pump(seconds)`: real-time clock; runs due 100 Hz steps (max 8 per call, 80 ms cap), then `blend()` = leftover / step.
- `advance()` / `playback_step()`: one step by hand; `blend()` = 1 (draw that step).
- `drawn_positions()`: previous + blend × (current − previous); a jump over 40 units in one step is treated as a reset and not blended.
- `set_interpolation(false)`: draw the current step. Simulation, replays and hashes never read the blend.
