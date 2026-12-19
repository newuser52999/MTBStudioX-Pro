# NPU tensor inference boundary — handoff, 17 December 2026

## Coordination and provenance

New original portable module, not a recovered owner NPU SDK draft. Base is
`codex/windows-integrated` at `ac29402fc8f2a5c092c55ddd17db0beb33529528`.
Independent from physics #77/#83, UMA/HIP #71/#72/#84, alternate #80 and LSR
#74/#79. Existing branch `codex/ryzen-ai-npu-inference-validation-20261217`
was still identical to #77 head `3d1ddf778e4bc7e5c8e662d44b5cd50f1cd86673`
when inspected on 17 Dec both at noon and at 16:04 Perth. No source from that
branch is overwritten. No AppShell, Editor, CMake, CI, packaging or existing
source changes. The existing detection and upscale selector are left intact.

## Contract

`mtb_npu_tensor_inference.hpp` is a C++17 synchronous local-only boundary.
A caller supplies the requested concrete tensor descriptors and local model
identity, and independently initialized runtime sessions for NPU/GPU/CPU.
Each session owns the responsibility for correct artifact verification,
actual runtime metadata, real hardware detection, placement evidence and
executing model weights. Exact identity, tensor names, data types, rank,
static/dynamic dimensions and checked byte products are compared. Supports
one input and one output, positive concrete extents or scalars, rank <= 8;
only -1 is accepted as a metadata wildcard. Input byte length and combined
input/staged-output cap checked before dispatch. Default cap 256 MiB is a
conservative configurable per-call policy, not a device/UMA capacity estimate.

A separately staged output for each route is committed only after successful
execution, exact actual placement (whole model, not preferred execution
provider or device detection), exact output shape/dtype/name and byte count.
A failed or partially written buffer never reaches the destination. NPU
can fall back to GPU then CPU only by explicit flags. CPU preference never
tries an accelerator. The CPU provider must actually run the same verified
model and return its real output; a missing executor or unconfirmed placement
never succeeds. Every attempted route has an explicit result. Mixed execution
is deliberately rejected instead of advertised as NPU/GPU acceleration.

## Evidence

`MTB_NPU_TENSOR_INFERENCE_TESTS.txt` records strict GCC 14.2 C++17/C++20 and
ASan/UBSan (leaks disabled), 240/240 checks each, including overflow,
dynamic shape, wrong model/provider/type/shape, policy, partial failure,
allocation/exception handling, aliasing and actual CPU fixture output.
NPU/GPU callback reports are mock fixtures, not hardware or model-accuracy
results. The source patch is a new-file patch; independently apply and compare.
No native AMD driver/SDK, ONNX model, MSVC, full build or performance validation.
The callback is a trusted synchronous adapter; C++ cannot prove it honored the
buffer bounds, immutable input, artifact identity or honest placement report.
This boundary does not implement the NPU runtime, claim acceleration, parse or
authenticate an ONNX file, infer dynamic output shape, account for provider
workspace/weights/global UMA, or integrate with UI or rendering. Callers must
serialize per-session operations and keep descriptors/callbacks alive.

## Next integration

1. Verify actual local model file/identity, license and runtime provider metadata;
   query runtime placement and bind a genuine Ryzen AI NPU session only after
   device, model and provider validation. Do not equate DXCore detection with
   successful inference. Bind independently verified CPU session for the same
   artifact; optionally bind supported real GPU session.
2. Confirm outputs against CPU baseline with a legally usable model on target
   Ryzen AI 9 HX 470 / Radeon 890M / 32 GB UMA and generic AMD/CPU systems.
3. Connect the shared UMA ledger for model/weights/provider workspace as a
   separate module, then connect actual upscaler output buffers and telemetry;
   leave off by default until the runtime and Windows validation pass.
4. Coordinate any build or AppShell/Editor integration with Claude. Do not wire
   this as a second provider or modify existing NPU branch without coordination.
