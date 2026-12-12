# Dino Crisis Modern Edition reference audit — 2026-12-12

Source: https://github.com/Rotmill/Dino-Crisis-Modern-Edition (main branch, README, LICENSE, mod/THIRD-PARTY.txt inspected).

## Project type
Fan-made modernisation of Capcom's 1999 Dino Crisis. The README describes a disc-based installer recompiling code extracted from **the user's own disc** and modernising controls, over-the-shoulder camera, graphics, aspect ratios, mod folder, character/room/texture/audio/video editing, and gamepad input. This is **not** a game engine SDK and is not a permitted source of Dino Crisis intellectual property for MTBStudioX Pro.

## License segregation (crucial)
- The author's *own mod files*: MIT (Copyright (c) 2026 ROTMILL), subject to preserving the MIT license and notices if actually incorporated.
- The PSX recompiler psxrecomp and the mod's changes to it: PolyForm Noncommercial 1.0.0. Not suitable for bundling in MTBStudioX Pro's intended commercial/pro export workflow.
- Original Dino Crisis code, graphics, levels, characters, voices and animations belong to Capcom; the project explicitly says compiled disc-derived games are for personal use and not to share or sell.
- Other declared dependencies include ufbx (MIT), SDL2 (zlib), Vulkan headers (Apache-2.0), llvm-mingw (mixed terms), stb_truetype (public domain) and additional libraries. These would each need a separate dependency/legal audit for direct reuse.
- The upstream README's suggestion to disable Windows Smart App Control is **not** incorporated into MTBStudioX Pro workflows. Signed and verifiable builds are preferable.

## General engine designs worth reproducing independently
1. Configurable fixed cinematic, over-the-shoulder and first-person cameras with level transitions.
2. Free camera available only within MTBStudioX Pro's own project developer mode.
3. Camera FOV and aspect ratio controls without stretching.
4. Original shadows, AO, AA and GPU quality presets in MTB LSR.
5. Customisable keyboard/controller mapping.
6. Exportable original games and locally loaded original/user-authored mods; no original Dino Crisis source or assets.
7. Quality-of-life options, diagnostics logs, installation/uninstallation and project-aware save/load.

## Integration completed in this review
- `WindowsNext/Source/Core/survival_camera_transition.hpp`: independent C++17 camera position/yaw/pitch/FOV interpolation with bounded input, deterministic smoothing and shortest-arc yaw.
- `WindowsNext/Tests/survival_camera_transition_test.cpp`: interpolation, validation and completion tests.
- Test registered with CTest in WindowsNext/CMakeLists.txt.

## Remaining
Scene camera transforms and render matrices; camera trigger volumes; over-the-shoulder obstacle avoidance; camera mode GUI; MTBX collision adapter; survival horror inventory, enemies and dinosaur-like **original creatures**; validated asset pipeline; actual Windows app build and gameplay tests.

No upstream code, compiled binaries, game disc files, shaders, assets, or recompiler were copied into MTBStudioX Pro.
