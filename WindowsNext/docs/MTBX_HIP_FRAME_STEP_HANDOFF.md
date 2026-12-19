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
