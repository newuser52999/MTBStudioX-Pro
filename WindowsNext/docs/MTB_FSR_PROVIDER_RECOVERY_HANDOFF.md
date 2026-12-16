# MTB LSR provider recovery — 2026-12-17 Perth

## Provenance and coordination
Recovered the truncated owner-supplied Google AI Studio header
`mtb_fsr_provider.hpp`, using that draft and the supplied implementation and
tests as the basis for the revised interface. This is not a byte-for-byte
recovery of the missing tail. The portable result implementation and corrected
provider are new work. No official AMD SDK code is included.

Repository: newuser52999/MTBStudioX-Pro. Reviewed PARALLEL_WORK.md, issue #14,
PR #69 (head ca5b91f80df254d1d215286085a0edb64cb5a9a4), PR #43 changed paths
and current branch search. Exact proposed provider paths returned 404 on main,
PR #69 head branch and codex/windows-integrated. That is not exhaustive
proof of absence. PR #43 owns cpu_upscale.hpp; PRs #65/#70/#71/#72 own separate
memory/quality/UMA/HIP work. Delivery branch:
codex/fsr-provider-recovery-20261217, based on refreshed PR #69 head after
coordination. No AppShell, Editor, CMake, CI, packaging or main edits.
Repository visibility is public; owner confirmed this and authorized
publication after the initial local recovery. The six proposed paths were
rechecked on main and the pinned PR #69 head, with no existing files found.

## Repair scope
- Stable C++17/20 Result<T> and Result<void> with checked access; no dependency
  on C++23 expected or conditional class layout.
- Explicit UMA input, no dedicated VRAM-size inference.
- GPU FSR paths are unavailable (including if the original SDK macro is
  defined). No GPU eligibility, optimized APU model, or bound runtime claim.
- CPU backend needs a real host callback; absence explicitly fails init.
  Callback is responsible for producing actual output and resource ownership.
  Host callback errors and exceptions propagate, and failed dispatch does
  not increment success or reset counts. Reset forwarded, retained on retry.
- Checked configuration, mode, size, nonfinite input and exact integer
  resolution math. Failed reinitialization preserves old state.
- Single render thread; callback must not reenter or move provider.
  Callback output atomicity and resource synchronization are host duties;
  provider guarantees telemetry transaction only.
- Default max render changed to 2560x1440 to match default 4K Quality.
  CPU modes assume host callback supports the requested valid dimensions.
- Reconstructed portable interface retains the Windows device/queue entry
  point. Native compilation not performed.

## Tests (actual, GCC 14.2.0 on Linux)
See MTB_FSR_PROVIDER_TEST_RESULTS.txt. Strict Release C++17/C++20, C++20
ASan/UBSan (leak detection disabled), and strict C++20 with the old
MTB_HAS_AMD_FSR_SDK=1 macro: each 37/37, process exit 0.
The test callback actually produces and checks a 4x4 nearest-neighbor
image from 2x2 input. It is test-only, not production CPU resizing.

## Integration remaining
Adapt the existing tested cpu_upscale.hpp (PR #43) to a real CPU buffer
and GPU readback/upload bridge when appropriate; do not duplicate its resize
implementation. Populate UMA from live architecture query. Add the actual
official SDK binding only after validating API, driver, hardware, resource
states, synchronization and image output. No native DX12, Windows SDK,
FSR ML dispatch, earlier analytical GPU dispatch, NPU, performance or full
build validation. Register the new source/test in the owner's build files
only through Claude's integration branch after coordination. The source
was initially saved locally and publication deferred until the owner
confirmed public visibility. The patch contains new files relative to
an empty path; review against a refreshed repository before applying.
