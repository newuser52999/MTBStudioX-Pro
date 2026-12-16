# MTBX HIP physics adapter candidate — 17 December 2026 (Perth)

Provenance: owner-pasted Google AI Studio MTBX HIP physics header, partial implementation, tests and Wave32/Wave64 audit; repaired in the overnight development workspace. New isolated adapter stacked on draft #72, base 164b18b7b6150df6aa84d6b855e1817e0ac005e3. Does not replace existing MTBX physics or change CMake, CI, UI, packaging or main.

## Correctness and limits
- C++17-compatible public types; no C++20 defaulted equality requirement.
- CPU semi-implicit integration validates every particle and parameter before writing, stages results, rejects non-finite output, preserves static particles, and commits only on success. Failed device execution cannot double-step: CPU fallback receives original state, not a partial GPU result.
- AABB broadphase uses inclusive overlap, canonical sorted unique pairs and separate checked candidate-work and output caps. Defaults: up to 1 Mi particles, 8 Mi candidate comparisons, 1 Mi output pairs. The hard policy ceilings are 4 Mi particles, 32 Mi candidate comparisons and 4 Mi output pairs. The candidate cap is calculated with bounded uint64_t arithmetic before launching. Exceeding output cap returns CapacityExceeded rather than dropping collisions.
- Native kernels use grid-stride indices, no hard-coded warp masks/shuffles, and 256-thread blocks subject to reported device capacity. Atomic pair count counts every overlap even after output capacity fills; host rejects count overflow relative to capacity. Count itself cannot wrap under the candidate limit. Atomic output order is canonicalized on the host.
- Native executor reuses the #72 HIP compute provider with CPU fallback disabled. The outer physics adapter alone decides CPU fallback. Simulation injection is a test seam and never increments HIP counters. Device availability and last completed execution path are separate; trivial no-op workloads do not increment operation counters. cpu_fallback_steps counts both CPU integration and broadphase operations.
- Native output checks catch invalid structure, non-finite/mutated immutable fields, changed static bodies, out-of-range/nonoverlapping/duplicate pairs and excessive count. Completeness of a trusted device executor is established by kernel design and CPU-reference parity tests, not by recomputing all pairs every frame. Do not use arbitrary untrusted device callbacks. Use serialized, non-reentrant access.
- This is bounded quadratic broadphase, not a spatial acceleration structure or a full MTBX solver. Per-call device allocations/transfers and CPU output staging are conservative; no performance gain, deterministic cross-GPU bitwise equality, asynchronous overlap, ragdoll/cloth capability, or actual engine wiring claimed. Do not substitute the candidate for the existing solver until real parity and performance validation.

## Executed tests
GCC 14.2.0 Linux:
- Strict C++17 and C++20: both PASS 67 portable checks using -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror.
- C++20 AddressSanitizer and UndefinedBehaviorSanitizer: PASS 67 checks (-g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer; ASAN_OPTIONS=detect_leaks=0).
- Hardware smoke C++17 host test source compiled to object with strict warning flags (not linked to native backend, not executed).
- Source patch checked with git apply --check in an empty directory. No HIP compiler/runtime headers, AMD GPU or MSVC available.

From WindowsNext in a portable environment:
```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror Source/Core/mtb_mtbx_hip_physics.cpp Tests/mtb_mtbx_hip_physics_test.cpp -o mtbx_test
./mtbx_test
```

## Native hardware acceptance (not executed)
Build owner must compile the core adapter and #72 mtb_hip_compute_provider.cpp with MTB_HAS_HIP_RUNTIME, compile mtb_mtbx_hip_physics_native.hip with matching supported HIP toolchain/device architecture, and link HIP runtime. Native test: Tests/mtb_mtbx_hip_physics_native_smoke.cpp. It enforces no CPU fallback, tests 257 particles (partial final group), CPU/GPU numerical parity, sorted AABB pairs, dense output overflow and telemetry. Run separately on actual gfx1150/Wave32 and a compatible Wave64 device; pass --gfx1150 --wave32 only if the expected target configuration warrants it, otherwise --wave64 on the respective Wave64 machine. A device with mismatched requested wave size must fail, not silently pass. Do not infer wave size from brand. Verify SDK compatibility for target OS/hardware; native sources have not been compiled in this environment. Register focused test and native target only via authorized build owner after review.
