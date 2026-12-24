# Vulkan device-local compute and 120 Hz rollback — source audit

Date: 2026-12-24
Target policy: C++20, Project V9, AMD-first, mandatory CPU fallback, zero CUDA.
Scope: reference/design audit only. No production runtime, Editor, AppShell, CMake root, CI, or Claude-owned files changed.

## Vulkan device-local memory proposal

The two-buffer staging/device-local design is appropriate for discrete GPUs when the workload is large enough to amortize upload/readback. Required sequence:

1. Create host-visible staging allocation with TRANSFER_SRC and/or TRANSFER_DST usage as required.
2. Create device-local storage allocation with STORAGE_BUFFER | TRANSFER_DST | TRANSFER_SRC usage.
3. Copy initial state staging -> device buffer.
4. Transfer-write -> compute shader read/write buffer memory dependency.
5. Dispatch compute workload.
6. Compute shader write -> transfer read dependency.
7. Copy device buffer -> readback staging.
8. Transfer-write -> host-read dependency; wait for completion fence/timeline semaphore before reading.
9. If staging memory is not HOST_COHERENT, invalidate mapped ranges aligned to nonCoherentAtomSize before CPU reads; flush host writes before GPU reads.

Do not claim discrete-VRAM bandwidth gains on integrated AMD UMA. On Radeon 890M / HX 470, DEVICE_LOCAL may refer to shared physical memory and host-visible/device-local combinations may be available; choose memory types from actual heap/type properties and benchmark. Device-local placement is not automatically a separate VRAM pool. Keep CPU deterministic fallback and enforce the shared 32 GiB UMA budget.

### Defects/omissions in supplied Vulkan harness

- The supplied code actually allocates one HOST_VISIBLE | HOST_COHERENT storage buffer and maps it directly; it does not implement the proposed staging + device-local buffers or transfer copies/barriers.
- It selects the first physical device and first compute queue, without scoring AMD/appropriate device, checking limits, or preferring compute-only queue where useful.
- It does not check memory-type search failure before using UINT32_MAX.
- It does not validate maxStorageBufferRange, maxComputeWorkGroupCount, workgroup size, heap budget, or allocation failure policy.
- It has no fence/timeline semaphore; queueWaitIdle is valid but coarse.
- It does not hash/verify output against a CPU reference. A single displayed agent is not correctness verification.
- Resource cleanup is not exception-safe; use RAII.
- GLSL roundEven and CPU rounding/FMA behavior need explicit parity policy. Do not claim cross-device bit-exact floating-point determinism without tests.
- Dispatching 1,200 loop iterations per invocation is reasonable for avoiding round trips, but must be benchmarked against chunked dispatches for watchdog, occupancy, and latency.
- For UMA, avoid unnecessary staging copies if direct host-visible/device-local allocation benchmarks better.

## Rollback code audit

The submitted 16-tick ring proposal has a critical replay bug. In on_remote_input_received(), after correcting past_tick, the resimulation loop overwrites every later p2_inputs slot with confirmed_p2. This destroys the per-tick input history and replays one input repeatedly. Correct behavior: replace only the corrected tick's remote input, retain all later local/remote inputs and prediction metadata, then replay each tick using its own stored input frame or deterministic prediction rule.

Further defects/risks:

- The demo's "5 tick delay" prediction is not a realistic hold-last-confirmed prediction: it injects a future stream element into the current tick, then later corrects an earlier tick.
- Ring slots lack absolute tick tags. Modulo indices alone cannot prove that a slot still contains the requested tick; store and validate tick identity for snapshots and input records.
- Snapshot history must include the pre-state at each tick and preserve the head state. Define tick semantics explicitly: snapshot[T] is state immediately before simulating input[T].
- Reject packets older than retained history, future packets, duplicates, and stale/out-of-order sequence numbers safely.
- A 16-slot ring retains at most 15 prior states when head points to next tick; size from maximum rollback window plus safety/confirmation policy.
- Local inputs must also be retained per tick. Re-simulation must replay the exact local input and corrected/previously confirmed remote input for every tick.
- Store confirmed input separately from predicted input; prediction must be reproducible and per-player.
- Hashing raw object bytes is invalid for portable deterministic verification because padding bytes may be indeterminate and object representation can vary. Serialize named fields in a defined byte order; hash canonical serialized bytes.
- Floating-point state may diverge across compiler/ISA/GPU due to FMA, rounding, denormals and math-library differences. For authoritative rollback, prefer fixed-point/integer state or tightly specified FP environment and tested same-platform determinism. Do not promise cross-platform bit-exactness from FNV-1a.
- FNV-1a is a diagnostic checksum, not a cryptographic integrity mechanism.
- The sample has no packet transport, acknowledgements, input sequence validation, state resync, disconnect handling, or thread-safety. It is a local harness only.
- A claim that 8–12 ticks replay in <0.05 ms must be measured on target hardware with release build and realistic game state; not assumed from SIMD alone.

## Required verification matrix

1. Corrected late input at oldest/newest retained tick; reject outside window.
2. Multiple distinct late inputs in reverse arrival order.
3. Replay preserves each tick's local and remote input; compare against authoritative reference.
4. Ring wraparound and stale slot-tag rejection.
5. Duplicate packet idempotence; same input produces no rollback.
6. Deterministic repeated replay from same canonical snapshot/input stream.
7. Randomized input-delay/jitter/loss and boundary tests.
8. Snapshot serialization round-trip and canonical hash tests.
9. 120 Hz fixed-step invariant; rendering interpolation remains separate.
10. CPU reference parity; SIMD parity; optional GPU parity under declared tolerance/authority policy.
11. Measure p50/p95/p99 rollback duration for 1, 4, 8, 12 and maximum-window replay.
12. Nine internal controller slots retained; maximum four local controllers; Survival Horror remains capped at two human players.

## Integration recommendation

Treat this as a shared MTBX deterministic simulation/rollback capability, consumed by fighting, racing, vehicular combat and other profiles. GPU compute is an optional batch/parallel workload path, not the authoritative network rollback state by default. Keep the CPU path authoritative until determinism and synchronization evidence proves another backend safe. Preserve useful formulas and the defect/lesson record even if a prototype is later replaced.

Status: design audit recorded; no production integration or target-hardware verification claimed.
