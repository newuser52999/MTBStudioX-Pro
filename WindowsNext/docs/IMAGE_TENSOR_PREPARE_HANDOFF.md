# Studio ReCreate / ReEdit: bounded image tensor preparation
2026-12-21 Perth — © 2026 MTBSTUDIOX — MTBSTUDIOX PRO. All rights reserved.

## Narrow scope and provenance
Base: claude-physics-development `5e958fceb0591ec49180c485e113de1f3e6fb81f`. Refreshed Issue #14 (189 comments), PARALLEL_WORK, BUILD_CHECKLIST, WORK_SPLIT, five complete trees (physics, graphics reconciliation, main, codex/windows-integrated, work/four-engine-completion), open PRs including #99/#100 file lists and DeepSeek PR search. Existing clone preview/workspace and reconciled clone processing/router/registry inspected. No matching image-to-padded-planar-F32 helper located in inspected source; the fit, resize, memory and inference contracts already exist. This is a small reusable candidate, not a running model or permission bypass. Only authorized original/licensed source assets should reach it.

Reference: https://github.com/deepseek-ai/Janus/blob/main/janus/models/image_processing_vlm.py (verified blob `367dee106453669e94f91cd364228fbbfa38e8bf`). Only high-level resize/pad/channel-layout/optional-normalization concepts used; no Python, model, runtime, CUDA or dependencies copied. Janus bicubic antialias, floor and minimum clamping are NOT this helper's bilinear, nearest-pixel containment and minimum-rejection policy. No Janus tensor parity is claimed. Mean, deviation and padding are explicit per-model policy; no model enabled.

Existing exact input blobs:
- image_fit.hpp 607b5535cd9c5a2803ad3e45e268838057abe61e
- cpu_upscale.hpp 309b381b43de923b4c47e6c1148882070484b5aa
- image_budget.hpp 8bd60f5e9ea8b760ec084fc35418dbcb285cb1b2
- rgba_image.hpp a6f1b793076278fab0e1f355f3584bf28f4effdb
- upscale_runtime.hpp 500722e065aca91696338a978c93dcea04864471
- reconciled mtb_uma_memory_manager.hpp f28f611824b2c9a4b584f8e5866475eda0123002 (not on physics base).
No existing file changed. The upscaler runtime stays authoritative for upscaling; the new preprocessing helper calls its existing native CPU resize kernel directly, not the upscaler provider selection.

## Caller contract / Claude handoff
Call mtb::images::prepare_image_tensor with a decoded RgbaImage, an explicit ImageTensorSpec, a caller-admitted available byte allowance and existing output/geometry. Size validation before division; reuse contain fit and native CPU resize; nearest-pixel dimensions; odd extra padding right/bottom; optional float32 normalized planar RGB; explicit padding RGB, ignored alpha (composite upstream if needed). Reject invalid buffers, minimum, nonfinite/unstable normalization, excessive dimensions, over-256 MiB tensor and insufficient budget. Output+geometry publish transactionally. 256 MiB tensor cap chosen as a conservative local limit, not hardware measurement. Existing image_budget accounts for worst-case resize + tensor plus old destination capacity. Shared UMA caller serializes reservations/accounting, passes admitted allowance, and keeps retained output tracked; helper neither reserves nor evicts. Actual global reservation lifetime and model-specific decoder/compositing/interpolation contract must be wired and verified by the integrating owner. No fabricated model readiness.

Register WindowsNext/Tests/image_tensor_prepare_test.cpp in existing C++20 test list if accepted. Build with MTB_TEST_SHARED_UMA only on reconciled source containing the real ledger. Verify explicit model preprocessing spec and parity before enabling any provider. No AppShell, Editor, CMake, CI, project v9, audio, existing model registry or shared runtime change.

## Executed evidence (GCC 14.2.0 Linux)
Source and dependency copies verified by Git blob SHA. Strict options -std=c++20 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror.
- Existing image_fit, image_budget, cpu_upscale, upscale_runtime tests: strict -O2 -DNDEBUG, exit 0 (4/4).
- New test: strict -O2 -DNDEBUG, -O0 -g, ASan+UBSan -O1 -g -fno-omit-frame-pointer -fno-pie -no-pie: 81,728 checks PASS each.
- Same test with -DMTB_TEST_SHARED_UMA against exact reconciled ledger: 81,736 checks PASS each; synthetic 32 GB reference configuration, not measured AMD hardware. Low available memory refused; release allows success. Sanitizer flags ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=halt_on_error=1; no leak-sanitizer certification.
- Base returned 3 successful push runs and 8 successful PR runs, including Windows fast/smoke/Qt (existing CI only, not this candidate). No matching reconcile PR runs returned.
- No real model, GPU/NPU, Windows/MSVC, GUI, full CTest or package test. No audio changes; no concrete missing audio requirement verified.

SHA-256:
- a63035922cecae2590021f558c0718b61527c88444ef862bc2515dcc050a9bef  WindowsNext/Source/Core/image_tensor_prepare.hpp
- 6c11da4769b8f950c0cb17fc9799295356455cf2ac7e570e6d25ac2e0e953da3  WindowsNext/Tests/image_tensor_prepare_test.cpp

## Reference notice (MIT)
Copyright (c) 2023-2024 DeepSeek.

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
