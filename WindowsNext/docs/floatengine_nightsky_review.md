# FloatEngine and NightSkyEngine architecture review (2026-12-12)

## FloatEngine
Source: https://github.com/Marco-Puig/FloatEngine
Root license: MIT, Copyright (c) 2021 Marco Puig.
C# desktop project built for .NET Framework 4.7.2 with XNA/FNA; the README claims Vulkan, OpenGL, Metal and DX11 through its stack and targets 2D/basic 3D, especially 2.5D.
Relevant source areas: editor, animation editor, sprite/game object hierarchy, simple object bounds/collision flags, layering, asset pipeline. The `packages/` directory includes libraries with separate terms. Do not treat FloatEngine's MIT license as licensing all bundled third-party binary dependencies.
Decision: capture generic scene organization only in independent, C++17 code. Do not incorporate existing C# code, FNA binaries or Unity/XNA pipeline.

## NightSkyEngine
Source: https://github.com/WistfulHopes/NightSkyEngine
Root license: MIT, Copyright (c) 2023 WistfulHopes; repository README specifies Unreal Engine 5.7, with `lowend` branch for lower fidelity.
A 2D/2.5D fighting game framework whose plugin source contains `Battle/`, `CharaSelect/`, `Data/`, `Input/`, `Network/`, `UI/`, `CollisionEditor/` and bundled `GGPOUE4/`.
Decision: use design references for fixed-step combat logic, deterministic collision data, fighter states, input mapping, training/debug tools, separate battle scenes and optional rollback networking. Do not import Unreal-specific components, plugins, copyrighted content, or GGPOUE4 without separate licenses, technical checks and user consent.

## New original shared module
`WindowsNext/Source/Core/scene2d.hpp`: independent 2D/2.5D scene object metadata, stable ID, render-depth ordering, simple AABB bounds queries, add/remove.
`WindowsNext/Tests/scene2d_test.cpp`: collision and depth sorting regression.
`WindowsNext/CMakeLists.txt`: CTest registration `scene2d_test`.

This is **data/logic only**. Neither the renderer nor actual gameplay is connected yet. AABB is deliberately a simple broadphase test, not a replacement for MTBX collision physics.

## Next
Integrate `scene2d` with MTBX physics contacts, editor asset database and MTB LSR scene draw list; add fighting gameplay command-buffer regression; test all modules under Windows CI. Never claim full playable fighting/platformer integration from isolated helpers.
