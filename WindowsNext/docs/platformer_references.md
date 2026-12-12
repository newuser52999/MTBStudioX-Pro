# Platformer / Metroidvania source review (2026-12-12)

This file records *reference research*, not incorporation of third-party engines or assets. MTBStudioX Pro remains an independent, local-first creator application.

| Reference | Source | Verified licensing | Findings | Integration decision |
|---|---|---|---|---|
| SummerEngine/template-2d-platformer | https://github.com/SummerEngine/template-2d-platformer | MIT in repository LICENSE (Copyright 2026 Summer Engine) | Jump buffer, coyote time, dash, abilities, seven-room navigation, quests, boss, save system | Original C++ movement module; no imported scripts/assets. Summer Engine-specific proprietary components are excluded. |
| WhythZ/Metroidvania | https://github.com/WhythZ/Metroidvania | MIT in repository LICENSE (Copyright 2024 Jichen Zong) | Unity-based entity/state, skills, buffs, inventory, UI, audio and save/load | Candidate architectural reference only; no Unity runtime dependency. |
| knowercoder/BloodFX | https://github.com/knowercoder/BloodFX | MIT in repository LICENSE (Copyright 2023 Knower Coder) | Unity URP particle splashes and decals | Candidate optional cosmetic VFX; author original MTB LSR particles and decals rather than importing Unity-specific assets. |
| RoundBearChoi/2.5D_Platformer_Unity_URP | https://github.com/RoundBearChoi/2.5D_Platformer_Unity_URP | No root LICENSE file found on clean_import branch | Unity 2019.4 2.5D platformer project | Ideas-only reference; do not copy source, models or assets without explicit license grant. |
| GitHub metroidvania-engine topic | https://github.com/topics/metroidvania-engine | Each repository requires its own license check | Search/discovery listing | No direct dependency. |

## Integrated original C++ baseline
- Source: `WindowsNext/Source/Core/platformer_motion.hpp`
- Regression: `WindowsNext/Tests/platformer_motion_test.cpp`
- CTest: `platformer_motion_test`
- Locomotion: horizontal acceleration; gravity/fall clamp; jump buffering; coyote window; optional double jump; short directional dash.
- Engine-agnostic data model: no Unity, Godot, assets, shaders, game level content or external game runtime.
- The world/collision adapter must apply floor/wall contacts and correct character position each physics step. Motion logic alone is **not** a playable platformer.
- Tests and CI must pass before runtime integration is declared verified.

## Pending development
MTBX collision/ground-contact adapter; stage-generator room transitions and ability gates; enemy AI/combos; camera depth layers and MTB LSR decals; saved ability progression and asset database; playable GUI preview; Windows and export validation.

**License note:** MIT license permits compliant reuse with its copyright/license notices, but third-party art, packages and engine runtimes can carry different restrictions. This integration only reimplements generic movement ideas in original code.
