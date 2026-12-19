# MTBStudioX Pro — MOAT / AMD HIP migration handoff

Date: 2026-12-16 (Perth). Research and migration readiness only; no translated kernels, compiler run, GPU test or measured speed-up in this change.

## Verified scope

Integration candidate: PR #67 head `3ac790b7a72b52d491670ca76ff12a579f609031`.
GitHub default-branch code search for `cuda_runtime.h`, `cudaMalloc`, `__global__`, and `hip_runtime.h` returned no matches. Branch-name searches for hip, rocm and cuda returned none. Comparisons against main for the candidate and claude-physics-development exposed physics headers/tests, not obvious CUDA/HIP source filenames. These checks are **not** a full-tree audit of all branches and cannot prove that no kernels exist. The original local renderer sources were reported missing from the repository; do not recreate or port absent sources merely to report progress.

## Targets

- Primary additional user-requested profile: AMD Ryzen AI 9 HX 470, 32 GB system RAM, Radeon 890M (RDNA 3.5, gfx1150), 12 CPU cores/24 threads, NPU up to 55 TOPS. Shared RAM is not dedicated VRAM; use actual queried budgets, not 32 GB as an allocation allowance.
- Retain legacy Windows CPU/DX12 path for Ryzen 7 7800X3D integrated graphics. This APU is not listed by model in the official Windows HIP SDK support table checked today.
- AMD lists HX 470 in the ROCm 7.2.1 Ryzen PyTorch matrices for Windows 11 and Ubuntu 24.04.4. Windows PyTorch support is not equivalent to full ROCm or native HIP SDK support. Probe native HIP device/compiler/runtime availability independently; do not enable a backend from CPU branding or GPU architecture alone.
- NPU execution is a separate inference provider. Require successfully loaded execution provider, compatible device and model, and successful inference; do not report GPU or NPU acceleration from mock callbacks or a CPU copy.

## Local-first migration process

Adopt MOAT's intake, plan, port, review, and hardware validation process inside the private project. Do not send private sources to an external MOAT service or fork/publish externally without permission. Do not automatically pull paid dependencies or change ownership/licensing. Check redistribution terms for every dependency included in installers. No edits to main, Editor, AppShell, CI, Windows packaging, or owned CMake files in this handoff.

1. Inventory a recovered Git tree, including tracked .cu/.cuh/.hip files, CUDA runtime/library calls, inline device assembly, NVIDIA-only compiler flags and optional dependencies. Keep the scan read-only. In Git Bash from the repo root:
   ```bash
   git ls-files '*.cu' '*.cuh' '*.hip'
   git grep -n -I -E 'cuda_runtime|cudaMalloc|cudaMemcpy|cudaLaunch|CUDA::|CUDAToolkit|cuBLAS|cublas|cufft|curand|cusparse|nvrtc|__global__|__shfl|__ballot|hip_runtime|hipMalloc|hipLaunchKernelGGL|gfx1150' HEAD -- '*.cpp' '*.hpp' '*.h' '*.c' '*.cu' '*.cuh' '*.hip' '*CMakeLists.txt' '*.cmake'
   ```
   Review matches, including comments and HIP-compatible kernels, before classifying. git grep exit 1 means no matches, not a build failure. If nothing deployable is located, recover the actual source first. Preserve the exact baseline SHA.
2. Plan one real compute module at a time (MTBX physics, collision/particle kernels, terrain, animation, or existing CUDA AI integrations). Keep CPU reference algorithms and fallback. DX12/FSR/OpenGL are not CUDA translation targets; NPU needs independent integration.
3. Use AMD HIPIFY for migration: hipify-clang for compilation-aware translation when source, CUDA headers and compile flags are present; hipify-perl for simpler mappings. Use the installed tool's help and examination mode before translation; translate only a separate branch or copy, not the original working tree. Review unsupported CUDA libraries/PTX, launch sizes, wave32/wave64 assumptions, shared memory, atomics, stream synchronization, numerical accuracy and error handling. Retain C++17 compatibility where the current build requires it; C++20 only on explicitly configured targets.
4. Test each changed module against a deterministic CPU reference (including bounds, odd sizes, empty input, failure recovery, and memory exhaustion). Preserve explicit backend errors and CPU fallback. Check compilation of SDK-absent and SDK-present variants; no fake-success stubs. Build, run and record on supported AMD hardware. Test wave32/wave64 where applicable; Windows checks are a separate gate. Compare actual output tolerances, timing and peak shared/local memory. For the 32 GB HX 470 profile, exercise several allocations against the live budget and validate graceful fallback. Capture driver, GPU architecture, compiler, SDK version, exact commit and logs.
5. Offer optional HIP enablement to the integration owner only after CPU and HIP correctness pass; don't change the current required build or hard-code gfx1150 for all users. Maintain CPU-only builds and preserve existing DX12 paths. Benchmark before claiming improvement.

## Acceptance

- Inventory report with real source paths and source owner; no source means no migration claim.
- Per-module source diff and regression tests, exact tested commit, and reproducible build command.
- Native HIP runtime proof on supported target hardware, no simulated success; Windows and Linux separately recorded.
- Actual memory pressure and fallback tests for 32 GB UMA; NPU provider proof separately recorded.
- No automatic merge, no protected-file changes, no redistribution without license review.

## Primary sources (checked 2026-12-16)

- https://github.com/AMD-Ecosystem/moat
- https://rocm.blogs.amd.com/software-tools-optimization/moat-agent-ports/README.html
- https://rocm.docs.amd.com/projects/HIPIFY/en/latest/index.html
- https://rocm.docs.amd.com/projects/radeon-ryzen/en/latest/docs/shared/hipsdk/reference/system-requirements.html
- https://www.amd.com/en/products/processors/laptop/ryzen/ai-400-series/amd-ryzen-ai-9-hx-470.html
- https://rocm.docs.amd.com/en/latest/reference/gpu-specs.html
- https://rocm.docs.amd.com/projects/radeon-ryzen/en/latest/docs/compatibility/compatibilityryz/windows/windows_compatibility.html
- https://rocm.docs.amd.com/projects/radeon-ryzen/en/latest/docs/compatibility/compatibilityryz/native_linux/native_linux_compatibility.html
