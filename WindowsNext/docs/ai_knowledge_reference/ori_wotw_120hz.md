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
