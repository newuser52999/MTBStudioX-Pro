# Ori and the Will of the Wisps — 120 Hz mechanics reference

**Status:** reference implementation added; isolated logic checks performed; application integration and Windows product build are pending.

## Scope

This is an original, configurable approximation for MTBStudioX Pro's platformer profile. It is not Moon Studios source code, a Unity engine modification, or a claim that the listed numeric constants reproduce Ori's proprietary tuning.

Files:
- `ori_wotw_120hz.cpp` — dependency-free C++20 model.
- `ori_wotw_120hz.py` — Python cross-check.

## Modelled systems

- Fixed-step movement at 120 Hz with separate rise, apex and fall gravity regimes, terminal fall speed and one-shot early jump-release velocity cut.
- Ground/air acceleration, jump and double-jump state.
- Bash release with normalized aim vector, Ori impulse, equal-and-opposite target velocity direction, and air-resource reset. The target/player speed magnitudes are independent tunables; this is not a mass-conserving physical collision.
- Grapple reel toward an anchor and detach pop.
- Omnidirectional Launch with an energy cost.
- Weapon damage with combo, additive shard bonuses, optional flying-target bonus and floor quantization.
- Melee energy gain, Spike energy spending and Regenerate life restoration.

## Numerical and safety notes

- `dt` is bounded to (0, 0.05] seconds; the intended production caller uses exactly (1/120) s.
- Inputs and important state values are checked for finite/range validity.
- Movement and combat are separate deterministic operations; the host simulation owns ordering, pause semantics, collision response and rollback snapshots.
- Bash aim/bullet-time is represented by an explicit release operation. The host must freeze the relevant world systems during aim; this helper does not pause a global engine clock.
- Grapple collision/occlusion, target selection, weapon hitboxes, animation events, damage reception, and network rollback are not implemented here.
- Shard values are data-driven examples, not verified in-game values. Reckless-style incoming-damage modifiers are retained as reference knowledge but are not applied to an incoming damage pipeline in this helper.

## Verification record

- C++20 standalone model compiled with strict warnings (`-Wall -Wextra -Wpedantic -Werror`) and executed successfully in an isolated local harness.
- Python arithmetic cross-check completed successfully; sample output: peak Y 9.522, boss HP 1539, remaining energy 3.95.
- Added C++ assertions for Bash, melee, Spike, healing, Launch magnitude, grapple reel/detach, flying-target shard damage, and invalid movement input.
- These are focused reference checks, not a full MTBStudioX Pro build, Windows/MSVC build, target-hardware test, or runtime integration test.

## Integration handoff

Do not edit Claude-owned AppShell, Editor, root/WindowsNext CMake files or CI in this branch. The owning integration pass should:
1. Add the header/model to the platformer profile's character movement/combat service.
2. Use the existing fixed 120 Hz scheduler and MTBX collision/query interfaces.
3. Make Bash freeze/aim behavior explicit and deterministic across rollback.
4. Route Shard modifiers through the shared weapon/damage/energy systems rather than duplicating them per game profile.
5. Add focused CTest registration and Windows x64 smoke coverage.
6. Validate balance constants from authorized references/gameplay captures before treating them as production defaults.

Keep this document and source in the AI algorithm knowledge catalogue even if a later production implementation supersedes the prototype.


## Existing MTB platformer integration follow-up

Repository inspection found an existing platformer stack on `claude-physics-development`:
- `platformer_motion.hpp`: existing coyote time, jump buffering, optional double jump and dash; uses **positive Y downward**.
- `platformer_physics_character.hpp`: stages motion through `PhysicsBridge`, then resolves against `InteractiveStage`.
- `stage_physics_bridge.hpp`: provider-neutral physics callbacks and character collision resolution.

Added an isolated adapter on this PR branch:
- `WindowsNext/Source/Core/ori_platformer_adapter.hpp`
- `WindowsNext/Tests/ori_platformer_adapter_test.cpp`

The adapter deliberately reuses the existing `Motion`, `Input` and `Tuning` data types without changing the shared platformer implementation. It translates Ori's conventional Y-up Bash/Launch aim into the existing engine's Y-down coordinate system, reuses coyote/jump-buffer/double-jump/dash state, and supplies asymmetric gravity, jump-release cutting, Bash target deflection, grapple reel/detach, Launch, shard damage, melee energy, Spike and healing helpers.

**Build status:** the test source is committed but has not been compiled in the repository's CMake/CTest workflow. No Windows/MSVC or target-hardware test is claimed. The PR branch contains the existing platformer headers, but the owning integration branch must reconcile its current head before cherry-picking or merging. Claude owns CMake/CI and application wiring under the current coordination ledger.


### Adapter hardening pass (2026-12-24)

A follow-up source review found that finite input values can still overflow during integration (for example, a large position plus a large finite velocity). The adapter now computes movement, Bash, Launch and grapple changes in candidate state and commits only if the result remains finite. Combat damage inputs and computed products are validated before health or energy are changed. Regression assertions were added for overflow rejection and unchanged state.

These are source-level changes only. The new test still requires C++20 compilation and execution in the repository's coordinated CTest workflow; no pass is claimed.


### Wall traversal follow-up (2026-12-24)

Added configurable wall-slide and wall-jump helpers to the existing-motion adapter. They require an explicit host collision-query result and a horizontal wall normal; the adapter does not infer contact from proximity. Wall sliding clamps downward speed, while wall jumping applies an outward horizontal impulse and upward velocity, clears coyote/jump-buffer timers, and commits only after finite-state validation. Regression assertions cover the clamp, direction, and rejection when contact is absent.

Still pending: compile/run this updated test in the repository's C++20 CTest workflow and wire the contact result from the MTBX-backed character collision step. The adapter alone does not yet implement wall geometry or production collision queries.


### Wall-slide correctness refinement (2026-12-24)

The first wall-slide helper clamped velocity symmetrically. Because the shared platformer uses positive-Y-down coordinates, that would incorrectly limit upward movement as well as downward sliding. Corrected it to cap only positive (downward) velocity and preserve negative (upward) velocity. Added a conversion helper for the existing stage resolver's `hit_left`/`hit_right` flags into a horizontal wall normal; simultaneous or absent side hits are treated as ambiguous and rejected. Added assertions for both mappings, ambiguous contacts, downward clamping, and upward-velocity preservation.

Still awaiting coordinated C++20 test compilation/execution; these assertions are committed but not claimed as passing.
