# Real ONNX CPU inference adapter — handoff, 17 December 2026

## Scope and provenance

Stacked on draft #86 exactly at `28183ff2433603f4fca33ae30a06012e60f5247f`.
Owner supplied a Google-generated header and initial regression test for
`mtb_onnx_cpu_npu_adapter`, but the promised implementation file was absent.
This revision retains the proposed names and core API; the implementation and
expanded tests are original, compiled against the exact existing #86 contract.
The user-proposed 1.32 compatibility is not established; verified on host
ONNX Runtime 1.21.0. No new external model binary, SDK headers or binary is
committed; official SDK headers were acquired just for the test from
https://github.com/microsoft/onnxruntime/tree/v1.21.0/include/onnxruntime/core/session
and each Git blob hash is recorded in the test evidence. ONNX Runtime is
an optional external dependency; no CMake, CI, packaging, AppShell, Editor,
previous branch, main or other engine source edits.

## Implementation and integration contract

- Disabled by default: compile the adapter without the macro (no SDK needed),
  or explicitly enable `MTB_ENABLE_ONNX_CPU=1` and link the matching
  ONNX Runtime SDK/library. Disabled mode reports no available session.
- Only self-contained, caller-approved local single-input/single-output
  tensor models, no overridable initializers. The extended load options
  require a trusted synchronous verifier of the actual file bytes and model
  key before the same bytes are passed to the runtime. The caller must verify
  a trusted identity/hash, license, self-contained weights and absence of
  external dependencies/custom operators; the adapter does not independently
  parse ONNX security policy or implement cryptographic verification.
- The supplied positive model/file byte cap and per-call tensor cap (both
  default 256 MiB) are configurable, not global UMA bounds. Runtime weights,
  temporary allocations, thread pools, model graph workspace and copies across
  the outer #86 boundary are not globally budgeted. Reject conventional network
  path syntax; caller must keep model paths on authorized local storage.
- Actual initialized runtime input/output names, types and shapes determine
  metadata. Requested model key and concrete tensor descriptors must match;
  sizes, rank, type and byte limits are checked both through #86 and the direct
  callback. The caller supplies concrete dynamic dimensions; checked runtime
  output uses exact preallocated typed storage, not an unchecked returned buffer.
- No EP is appended; ORT's built-in CPU execution provider is the only execution
  route. The real Run succeeds, memory device/type/shape/byte count and output
  storage are checked, and only then is the staged result copied to the caller.
  CPU execution report is genuine. Unknown/failed execution is never presented
  as NPU or GPU. The callback safely owns shared runtime state and a single
  process environment; model sessions serialize Run. A failed file or model
  does not falsely imply CPU detection failed.
- Test fixture verifies known bytes against the original generated model;
  production still needs the application's real artifact verifier. No model
  downloads, no provider migration and no application wiring here.

## Verification

- Strict GCC 14.2 C++17/C++20, actual ONNX Runtime 1.21.0 on Linux x86-64:
  146/146 each. Actual float32 and int64 Neg ONNX graphs (generated in test,
  no external model files), static/dynamic shapes, unaligned buffers, output
  bytes, NPU-unavailable-to-real-CPU routing, fail-closed policy, direct failure,
  verified model rejection and callback lifetime.
- Same real adapter/test with C++20 ASan/UBSan: 146/146, leak checks disabled,
  precompiled ORT itself not instrumented. Disabled path 42/42 in each C++17
  and C++20, no runtime or inference. Inherited #86 portable 240/240 in both
  standards plus sanitizer.
- The system runtime emitted duplicate operator schema diagnostics on loading;
  reproduced 567 identical diagnostics with standalone ORT-only model load,
  which exited successfully. All adapter assertions still passed. This is a
  known environment concern, not evidence of a clean production SDK build.
  Rerun using a clean supported runtime on Windows before release.
- No real AMD NPU/iGPU/HIP hardware, Windows/MSVC, ORT 1.32 or full app tests.
  No inference performance or accuracy claim for production AI models.

## Next

Bind trusted model/artifact verification and budget reservations, use same
model and measured CPU output as reference for a real Ryzen AI NPU adapter.
Test the actual HX 470 / Radeon 890M / 32 GiB UMA target and generic CPU/AMD.
Coordinate later build/UI changes with their owners. No merge.
