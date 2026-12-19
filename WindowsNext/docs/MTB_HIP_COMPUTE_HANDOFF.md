# AMD HIP compute provider — isolated candidate, 2026-12-16

Source provenance: owner-pasted Google AI Studio HIP provider header, implementation and regression draft. New repaired module on the UMA ledger draft (#71). Existing source paths were absent at base 139c96ddee26b0fe5db0b2faad14f45de3c6b832. No application, build, CI, packaging or main changes.

## Design changes
- A detected GPU or allocated device buffer is NOT evidence of a GPU computation. `active_backend` records the allocation route; `last_execution_backend` records the successful compute path. Injected transports always report SimulatedDevice and cannot increment genuine GPU counters. The old silent identity-copy behavior is removed: a missing kernel is an error.
- Native HIP is compile-time optional (`MTB_HAS_HIP_RUNTIME`). Runtime enumerates devices and matches the architecture token exactly (not the Radeon product name). Native transport binds the owning device for operations; it creates its own stream and restores the caller device on scope exit. Failed allocation does not globally relabel existing device buffers as CPU buffers.
- Intentional API change: replace unsafe upload_async/download_async/synchronize_stream combination with blocking upload/download. The public interface does not retain host pointers; no promise of concurrent or pinned-memory transfer. Native copies use hipMemcpy; native compute callback queues only on supplied stream, then provider synchronizes before download. See AMD HIP memory API: https://rocm.docs.amd.com/projects/HIP/en/develop/doxygen/html/group___memory.html . True asynchronous support needs separate owned/pinned staging, completion tokens, and device-loss handling.
- Move-only RAII buffers carry a shared session identity and can safely retain the original transport after provider shutdown or move. Cross-provider and cross-session I/O is rejected. Explicit free and destructor release each buffer once. An ambiguous native free error leaves bytes charged in the live session rather than claiming successful release. On shutdown, old session accounting is no longer visible via the provider; global UMA accounting must retain resources until owners confirm actual release. Device-loss cleanup and device-restore failure reporting are not validated. Nothing here is a replacement for runtime memory-budget probing.
- GPU computation requires a supplied genuine HIP kernel (input, output, lengths, opaque native stream). CPU fallback requires an explicit semantically equivalent CPU kernel AND policy permission. No implicit fake copying/scaling. Staged output is published only when execution/download succeeds; callbacks must write the whole logical output. Ordinary direct download errors can leave partial destination contents; staged compute protects caller output.
- Serialized, non-reentrant API; callers must not change provider/session from callbacks. A callback may not retain device pointers, queue work on other streams, or change current device. Error reporting does not promise recovery from a lost GPU. A failed native synchronization is an error, not proof that all queued operations finished. Native cleanup is best effort. Do not use this as a sandbox for arbitrary kernels.

## Executed portable tests
GCC 14.2.0, Linux. Both strict C++17 and strict C++20: 78 checks passed each. ASan/UBSan C++20: 78 passed (leak checking disabled). Includes CPU and explicitly simulated device transfer, allocation, execution, failure cases, buffer move/destruction and session identity, staged output and telemetry assertions.

From WindowsNext:
```sh
g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror Source/Core/mtb_hip_compute_provider.cpp Tests/mtb_hip_compute_provider_test.cpp -o hip_provider_test
./hip_provider_test
```

## Hardware gate (NOT executed)
No hipcc, installed HIP SDK, AMD GPU, MSVC or real Windows build in this environment. Native HIP path and .hip smoke source are uncompiled. Hardware smoke strictly requires gfx1150, uses a real 256-thread byte-inversion kernel, refuses CPU fallback, verifies all 1024 output bytes and hardware-only telemetry. The build owner should compile Source/Core/mtb_hip_compute_provider.cpp with MTB_HAS_HIP_RUNTIME and link the matching HIP runtime, compile Tests/mtb_hip_native_smoke.hip with a compatible HIP compiler targeting gfx1150, and execute on a supported AMD device. Check SDK/device/OS compatibility for installed versions instead of assuming compatibility from CPU brand. On Linux with appropriate SDK, an example intended command (unverified here):
```sh
hipcc -std=c++17 --offload-arch=gfx1150 -DMTB_HAS_HIP_RUNTIME Source/Core/mtb_hip_compute_provider.cpp Tests/mtb_hip_native_smoke.hip -o hip_native_smoke
./hip_native_smoke
```
Windows target/SDK selection remains with CMake/CI owner. No actual performance gain or GPU compatibility claimed. Native GPU and CPU tests must pass separately; no mock pass counts as hardware validation. No production MTBX or upscaler kernels wired.
