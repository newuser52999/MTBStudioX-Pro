# MTBX HIP frame-step transaction — 17 December 2026 Perth

## Provenance / coordination

Base draft #77 (owner-derived MTBX HIP adapter), exact head
3d1ddf778e4bc7e5c8e662d44b5cd50f1cd86673. Verified existing source blobs:
- mtb_mtbx_hip_physics.cpp: 092f33f918bb02586852897e642797166e5a87be
- mtb_mtbx_hip_physics.hpp: 33f3ef5fc3fc359344e1085a5370e8f8c456bfe7
- mtb_mtbx_hip_physics_native.hip: 2b252d2ecd31b6e7ac0bdff264402f5f0f903ddf
- mtb_mtbx_hip_physics_test.cpp: 205c7f26069b5e43aaabf7ffbf69bce05d80d0a1
- mtb_mtbx_hip_physics_native_smoke.cpp: 1ba22539ce490475101c34c5e872ddaa001915c7

PR #77 already covers the owner particle integration draft and broadphase.
Treat it as the primary adapter; PR #80 is an alternative independently
authored broadphase reference, not an additional production collision path.
Do not stack or wire both as independent broadphases. Retain both drafts
until the owner reviews, then select one production path. Existing NPU
branch codex/ryzen-ai-npu-inference-validation-20261217 is being handled
separately; this candidate does not touch NPU or LSR. Checked issue #14,
branch/PR searches, coordination/checklist, and original header absent on
main, codex/windows-integrated, claude-physics-development and
work/four-engine-completion. New dedicated branch only, no merges.
No AppShell, Editor, CMake, CI, packaging or existing engine implementation edits.

## Transaction boundary

Previously, a caller advancing particles via step_particles and then
calling detect_broadphase_pairs could have an advanced particle state
even if the collision query rejected capacity or failed. The new
MtbxHipPhysicsAdapter::step_frame stages both outputs in one serialized
call and publishes only after every operation succeeds.

- Reject invalid particles/step parameters and comparison capacity before
  dispatch or staging allocations. Same limit calculation reused by
  standalone broadphase; no independent limit policy.
- Advance a copy exactly once using the existing device/CPU policy.
- Derive post-integration AABBs from finite positions and nonnegative
  radii. Use wider arithmetic and outward rounding, including the scale
  imbalance where radius or center disappears in double addition.
  Reject endpoints outside the finite float range without publishing.
- Generate canonical collision candidates through the existing adapter.
  On a capacity failure, callback exception, invalid candidate or
  allocation failure, caller particle and pair vectors remain unchanged.
- Mixed device and CPU suboperation routes are explicitly reported.
  Failed frame resets last_execution_path to None. Existing operation
  counters count completed suboperations, even if their frame rolls
  back; committed_frame_steps counts successfully published nonempty
  transactions, rolled_back_frame_steps counts failures after successful
  integration (not input rejection). Empty clears pairs without dispatch
  or claiming a frame step. One body advances without collision dispatch.
- Both swaps are nonthrowing for standard-allocator vectors, but no
  concurrent-reader atomicity is promised. Host must serialize simulation
  access and publish world state at its own boundary.

This is a bounded discrete particle/sphere-AABB transaction, not swept
collision detection, actual contact response, or a complete physics tick
for the existing engine. Staging can allocate several buffers; owner must
wire live UMA reservation and benchmark instead of assuming performance.

## Verification

GCC 14.2 Linux: strict optimized C++17 and C++20, plus C++20 ASan/UBSan
(leak checking disabled). Each mode passed original 67/67 plus new 133/133
checks. Tests cover post-step contact positions, repeat frames, static body
preservation, cap preflight, output-cap rollback, strict/mixed CPU fallback,
integration/query errors and exceptions, invalid output, empty/single-body
cases, scale imbalance/outward rounding and telemetry. Existing native
acceptance host translation unit compiled, not linked or run. Reproducible
patch and compiler log included. No native HIP SDK, actual AMD GPU or
MSVC in this environment, no measured speedup or Windows build.

Claude integration: register one focused test target in authorized build
files. Review #77 and #80 together before selecting a production
broadphase; use step_frame only when matching the real solver's snapshot,
stable IDs, world update & narrowphase publication rules. Verify HIP
kernel/device compatibility with hardware parity, actual live UMA memory
budget, and Windows MSVC. Do not enable GPU by CPU brand alone.

## 25 December 2026 Perth: MASTER-V9F completeness and adaptive CPU sweep

Continuation of the primary #77/#83 adapter, stacked on #270 exact parent
`8dc04a330f25e8e15c401242cd83a67e9b5203f3` (inherits #84 shared UMA
reservation changes). Do not wire the independent #80 reference as a second
production broadphase. #297 scene2d sweep is separate. No Editor, AppShell,
root CMake, CI, native HIP kernel, or other studios changed.

**Defect:** a device could return a unique, valid *subset* of real overlaps,
including an empty result or a cap-sized truncated list. The old validator
accepted it and step_frame could commit advanced particles with missing
contacts. Added fault-injection tests first: both old executables failed;
their unmodified 67 and 133 baseline checks had passed.

**Contract:** validate finite inclusive AABBs and the existing worst-case
N*(N-1)/2 candidate cap before every dispatch. Bounds that touch, including
zero-width and signed-zero endpoints, overlap. For N > 32, determine exact
1D candidate counts with sorted starts/ends and strict end < start expiry.
Choose the least candidate axis (x/y/z tie order), then sweep it. A common
intersection on an axis needs no sorting; zero candidates end the query;
small or >= half-dense sets keep canonical ID-order brute force. Scratch
is O(N) per call; output remains capped, canonical and complete. No change
to the conservative preflight even for sparse scenes. Device output must
be unique, sound, and have exactly the independently enumerated overlap
count. The verifier allocates no second pair vector. Incomplete success
is InvalidOutput in strict mode, and triggers the existing deterministic
CPU fallback if allowed. If the true output exceeds the cap, fallback
fails with CapacityExceeded. Failed frame publishes neither vector.
The CPU completeness check also runs for native success in strict mode;
it is validation, not a fallback route.

**Executed local verification:** GCC 14.2 Linux C++20 and C++17 release
`-O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion -Wsign-conversion
-Wshadow -Werror -fno-fast-math -ffp-contract=off`: 369 adapter checks,
148 frame checks, 1,261,215 independent brute-force oracle comparisons
per suite of adapter tests. C++20 ASan+UBSan (leak detection disabled)
same counts; 20/20 repeated runs of both release executables passed.
Native smoke host translation unit compiled (added 257-box sparse test),
no HIP SDK/kernel link/run here. Existing test sources used directly.

**Synthetic single-thread CPU A/B:** Intel Xeon Platinum 8573C cloud
container, GCC 14.2 C++20 -O3 NDEBUG strict FP, identical fixtures, exact
original and updated implementations linked in one process under separate
namespaces. One warm-up, 9 timed runs (alternating order), median wall
time; pair vectors compared exactly each time; no affinity/frequency pinning.

| Fixture | Bodies | Pairs | Original ms | Revised ms | Ratio |
|---|---:|---:|---:|---:|---:|
| x-sparse | 4000 | 2000 | 8.30839 | 0.177410 | 46.83x |
| y-sparse | 4000 | 2000 | 12.8472 | 0.186650 | 68.83x |
| z-sparse | 4000 | 2000 | 19.0068 | 0.183397 | 103.64x |
| 20x20x10 grid | 4000 | 45096 | 16.8572 | 11.0694 | 1.52x |
| dense identical | 512 | 130816 | 1.05820 | 0.967201 | 1.09x |

Sparse fixtures have reversed spatial coordinates and duplicate intervals
of width 1 separated by 3, with full overlap on other axes; grid boxes have
extent 1.25 on each axis. Dense fixture all unit boxes identical. Existing
test's optional `-DMTB_MTBX_BROADPHASE_BENCHMARK` separately compares revised
function with independent oracle (5-run median, 25 extra equality checks).
These are not whole-frame or AMD hardware benchmarks. Dense worst-case
remains O(N^2); pair sorting on sparse output is O(P log P). The host
completeness verifier adds work on device success. Scratch is bounded by
the existing candidate/body preflight, but host buffers are not individually
admitted through the shared UMA ledger by this change. No claim of 120 Hz
under all loads, continuous collision detection, actual contact response,
native GPU performance, MSVC compatibility, or full-product integration.

Reproduce from repo root (substitute frame_step for physics for second test):

    g++ -std=c++20 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion \
        -Wsign-conversion -Wshadow -Werror -fno-fast-math -ffp-contract=off \
        WindowsNext/Source/Core/mtb_mtbx_hip_physics.cpp \
        WindowsNext/Tests/mtb_mtbx_hip_physics_test.cpp -o mtbx_test
    ./mtbx_test

For native acceptance, build existing HIP source with the user's verified
Wave32 and Wave64 toolchain and run the smoke gate separately; never imply
native hardware verification from simulated or host-only builds.
