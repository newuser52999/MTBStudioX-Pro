# OpenMK fighting-engine reference review — 2026-12-12

Source: https://github.com/Lazin3ss/OpenMK (default branch `main`). README and root directory inspected.

## Summary
OpenMK is an Ikemen GO-oriented Mortal Kombat-style development library, **not a standalone engine**. It organizes features into separate content systems: battle plan logic in `external/mods/battleplan.lua`, common commands and constants in `data/`, character logic in `chars/model/`, and per-stage fatalities/transitions using attached characters. No root `LICENSE` file was found during review. Do not presume a right to copy scripts, content or game assets.

## Suitable original patterns for MTBStudioX Pro
- Separate fighting-game modes and team-size rules from rendering, input, animation and physics.
- Configurable 1v1, 3v3 and 6v6 team elimination with explicit defeated/next-active slot state.
- User-selectable automatic teammate entry, with manual roster selection when disabled.
- Distinct per-character command definitions and animation/move metadata.
- Stage-local environmental finisher triggers with developer-controlled availability.
- Reusable round/match controller independent of the game/editor runtime.

## Current implementation
- `WindowsNext/Source/Core/fighting_team_elimination.hpp`: original C++17 fighting team/roster state rules, selectable 1/3/6 team size, automatic and manual next-fighter selection, win conditions.
- `WindowsNext/Tests/fighting_team_elimination_test.cpp`: deterministic roster switching/KO/invalid input regression.
- CTest target `fighting_team_elimination_test`.

## Boundaries
No OpenMK/Ikemen GO scripts, Mortal Kombat characters, copyrighted stages, gameplay assets or executable dependencies are incorporated. The shared engine SDK remains independent. Further game-specific naming/finisher content must be original and user-authored.

## Still pending
Actual integration with MTBX collision and hit reactions; universal controller/input mapping; command buffer and move parser; animations/combat timing; stage finishers; tag-in transitions; local-versus networking separation; runtime/UI; CI and gameplay test validation.
