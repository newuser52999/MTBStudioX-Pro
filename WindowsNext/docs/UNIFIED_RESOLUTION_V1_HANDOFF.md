# Unified MASTER resolution V1 — Claude handoff
© 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.

## Scope and dependency
This is an isolated, owner-approved public integration candidate stacked on the
existing presentation handoff (PR #338); review that dependency once. Do not
merge, modify main, change repository visibility, copy its files into a second
engine, or publish a private archive. Preserve project V9 and existing Clone Mode.
No weights, data, learning, private precision/router code, credentials or
private AI provider implementation are supplied here.

The shared native RGBA8 sampling lattice and tile admission/execution are real
C++20 code, with adapters for existing alpha-aware 2x and area-resize entry
points. Existing legacy bilinear/GPU/NPU selection remains intact; do not
silently change its output. The explicit resolution API has no external model
dependency. The 9 consumers and Local/Online/Mixed fields are request metadata,
not proof of live studio/AI dispatch. AI/Hybrid without a qualified adapter
reports ProviderUnavailable unless caller explicitly allows native fallback.
Automatic currently chooses native.

## Claude's limited, prioritized work
1. Refresh Issue #14, active branches and this stacked draft before edits.
   Own AppShell/Editor, root CMake/CTest and Windows build wiring only (no
   duplicate engines, no broad refactor, no replacement of private modules).
   Register the public test once; keep the previous presentation clock and
   120 Hz deterministic gameplay separate from presentation FPS on final
   reconciliation.
2. Wire one control/schema to Game, Asset3D, Animation, Movie, Simulation,
   App, Web, ReCreate and ReEdit where each studio actually exists. Independent
   low-resolution preview, source/master and output/scale; 240p through 32K,
   custom; 30/60/120/144/240/320 FPS and previous PR's other choices. Keep
   32K offline tiled, not a real-time FPS promise. Geometry LOD, textures,
   material channels, image/video export need appropriate independent
   semantics; do not label 8-bit RGBA filtering an HDR/geometry solution.
3. Reuse existing native provider registry, GPU/NPU readiness, UMA admission
   and destination file transaction path. Explicitly distinguish native,
   qualified AI, fallback and unavailable; never download models automatically.
   Add no second upscaler or AI service. Use synthetic/test inputs only.
   Keep private H3.x/MTB AI 5.0 connection behind a later local interface
   qualification; never ask for or embed private weights or learning.
4. Compile Windows x64 Release, run focused and full CTest with checks active,
   verify actual Radeon 890M (DX12 capability/VRAM-budget/device-loss/fallback),
   optional HIP/NPU only when available; record logs, source SHA and platform.
   Confirm save/reopen/export, 720p->4K, 4K->720p, large master tile seams,
   cancellation without partial outputs. Do not claim physical GPU verification
   from Linux or CI alone. Return small draft PR(s) and exact blockers; no merges.

## Evidence from the public-only candidate
GCC 14.2 C++20 strict warnings-as-errors. From repository root:
```sh
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -fno-fast-math -ffp-contract=off WindowsNext/Tests/unified_resolution_test.cpp -o unified_resolution_test
./unified_resolution_test --large
```
78,670 checks, 0 failures with --large; ASan/UBSan (leak detection disabled)
78,668 checks, 0 failures. Full synthetic 30,720x17,280 -> 426x240 output,
405 tiles, 102,240 verified pixels, peak tile payload 5,323,264 bytes (not
whole-process RAM). Full synthetic 720p->4K and 4K->720p passed.
Linux CPU only; no physical GPU, codec, live GUI, HDR, model, or full MASTER
qualification. FPS is metadata here; no retiming or frame interpolation.
