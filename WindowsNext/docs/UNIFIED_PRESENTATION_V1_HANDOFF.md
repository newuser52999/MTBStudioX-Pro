# Unified MASTER presentation V1 — integration handoff

© 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.

Owner-approved public integration files only. The private MASTER source package,
model weights, permanent learning records, model configuration and proprietary
physics implementation are not included. Do not copy or publish those private
payloads. No merge requested.

## Scope and contracts

- Candidate branch based on Claude's public integration head
  `28b83e216417c3a77c31fc378253fddce7fed7ec`.
- `Source/Core/preview_pacing.hpp`: exact rational presentation deadlines,
  bounded late-frame coalescing, independent display/fixed/unlimited policy,
  standard presets 24 through 320 FPS. A custom rational rate can go above the
  preset catalogue for future hardware. An unlimited mode has no deadline.
- `Source/Core/preview_timer.hpp`: finite one-shot Windows timer wrapper with no
  global timer resolution change; use on the owning thread. Keep ordinary
  window timer fallback. Backend readiness, fence completion and presentation
  policy remain separate from desired frame deadlines.
- `Tests/unified_presentation_clock_test.cpp`: standalone public timing
  regression; optional explicit `MTB_TEST_PRIVATE_MTBX_V10` test runs
  the existing private 120 Hz MTBX state parity check only on an authorized
  checkout that already has its implementation. No MTBX implementation copied.
- All existing public gameplay simulation, graphics and project format are
  untouched. The public checkout still includes 60 Hz stage/survival paths;
  reconcile with the validated private 120 Hz runtime rather than silently
  changing those paths or claiming they are already 120 Hz.
- Keep existing `fixed_step_frame_pacing_test` and
  `gameplay_frame_timer_test`: they test simulation and gameplay countdowns,
  not presentation admission. Do not add a second simulation clock.

## Verification on the candidate source

GCC 14.2 C++17 and C++20 strict Release, each 695,109 presentation assertions,
0 failures. GCC C++20 ASan/UBSan, 695,109 assertions, 0 failures
(leak detection disabled due to workspace execution constraint). The exact same
test source with the explicit private MTBX opt-in passed 695,157 assertions,
0 failures on an authorized local checkout, preserving the 120 Hz simulation
hash at all tested presentation rates. The default public test explicitly
reports that MTBX parity was not run. These are checks within one executable,
not hundreds of thousands of separate CTest targets.

Example from the repository root:
```sh
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror \
  -ffp-contract=off WindowsNext/Tests/unified_presentation_clock_test.cpp -o presentation-test
./presentation-test
```

## Claude-owned integration and verification

1. Reconcile current branch and the public candidate once; keep a single
   presentation clock. Register the new test once in CMake/CTest and smoke,
   with assertions kept active. No direct edits to main.
2. Add Display / Fixed / Unlimited / Custom selection. The normal highest
   preset is 320 FPS; custom is for future hardware. Persist settings without
   breaking V9. Feed the finite cap to the owner-thread Windows timer; use
   backend back-pressure for unlimited, never a zero-duration busy loop.
3. The public Windows viewport currently calls Present(1,0), and the public UI
   has a 16 ms window timer. Wire the new rate policy, message-loop timer and
   native DXGI support; verify VSync, VRR and any supported unsynchronized
   presentation mode. Preserve synchronization and command fence requirements.
   If integrating the private preview clock trial, make its 60 Hz thresholds
   rate-aware. Keep renderer and gameplay updates independent.
4. Run Windows native Release, full regression, DX12, and actual Radeon 890M
   frame pacing checks. Also qualify Linux Vulkan/OpenGL when available.
   Report measured render/display/generated-frame FPS separately, with p50,
   p95 and p99 frame times, memory and value of matching visual quality.
5. Next: modular low-memory MASTER kernel and shared validated mathematics.
   Preserve existing interfaces, weights, permanent learning and authorized
   ReCreate/ReEdit/Clone Mode. Support Local AI, Online AI and Mixed AI;
   do not make private AI data public.
6. Separate offline creation target: 16K/32K tiled source assets, disk-backed
   tiles, quality-preserving downsampling, seam validation, compression and
   LODs. Real-time gameplay runs at practical output resolutions. This is a
   design requirement, not an implemented part of V1.

Physical GPU, native Windows timer compile/run, GUI integration, full MASTER
build, actual high FPS, 16K/32K production and performance gains remain
unverified. No OS kernel changes. No merges, no private uploads.
