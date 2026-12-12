# Survival Horror developer tools reference audit — 2026-12-12

Reference: https://github.com/praydog/REFramework (branch `master`).
GitHub topic discovery: https://github.com/topics/games-re-engine (the topic is a discovery index, not a software dependency).

REFramework is a C++ mod loader, Lua scripting platform, and VR/modding tool for **Capcom RE Engine games**, rather than a general-purpose survival horror game engine. Its root LICENSE is MIT (Copyright (c) 2019 praydog), with a condition to preserve the copyright/license notice in distributed copies or substantial portions. The README describes Lua plugin scripting, free camera, FOV slider, object explorer, time-scale controls, first-person, VR and various game-specific fixes.

## Approved engineering patterns
1. Offer editable camera modes: fixed cinematic, follow, first person, developer free camera.
2. Developer inspection tools: local game entity/object explorer, scene hierarchy, editable-safe parameters, pause/step/timescale.
3. Render diagnostics: optional scene timing, camera FOV presets, free camera preview.
4. Plugin architecture only for **user-created projects**, with explicit permission and isolation, versioned API and disable switches.
5. Optional VR support as a later renderer and controller integration, not copied from REFramework.

## Boundaries
- Do not port DLL injection, hooking, memory offsets, runtime patches, bypass mechanisms, third-party game scripts, or proprietary Resident Evil content.
- REFramework itself is not required by MTBStudioX Pro. No REFramework source, binary, scripts, data or assets are included by this audit.
- Review any nested dependency or third-party material separately if ever importing actual code.
- The RE Engine is Capcom's proprietary technology; do not imply access, compatibility, or ownership.

## Implemented original small module
`WindowsNext/Source/Core/survival_camera.hpp`: a renderer-independent policy for camera selection, FOV bounds, developer-only time scaling and free-debug access. `WindowsNext/Tests/survival_camera_test.cpp` verifies limits, access controls and resetting debug state, registered in CTest.

This is policy only. It is **not yet** a renderer camera, gameplay integration, scripting system, asset pipeline, VR backend, or finished survival horror engine.

## Next modules
- Scene transform/camera matrices and projection adapter to MTB LSR.
- Local project object explorer read-only first; safe mutation through undoable commands.
- Game-mode camera transition/trigger systems, then survival horror puzzle, inventory, AI and checkpoint workflows.
- Windows CI/CTest results and runtime GUI validation.
