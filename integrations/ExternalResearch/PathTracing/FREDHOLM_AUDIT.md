# fredholm renderer integration review — 2026-12-12

Source: https://github.com/yumcyaWiz/fredholm (pushed 2023-09-08).
License: MIT, Copyright (c) 2022 yumcyawiz; upstream LICENSE verified.
Reviewed: README, CMakeLists, fredholm/CMakeLists, renderer.h, denoiser.h, modules/pt.cu, modules/sampling.cu, .gitmodules.

## Engineering decision
Use as an **optional research reference and future vendor-specific provider** only. Do not make CUDA, NVIDIA OptiX, or OpenGL mandatory. The user targets AMD/Windows and must retain selectable graphics backends and local-first operation. Current WindowsNext uses C++17 DirectX 12 and the independently authored lsr_path_reference.hpp. Fredholm requires CUDA 11.7, OptiX 7.5 and optional OpenGL 4.6 per README; top-level CMake references an OptiX 8.0 Linux SDK path and sets C++/CUDA 20 by default: version/build inconsistencies must be resolved before any optional build. No compilation of upstream was performed.

## Useful capabilities to model independently
- Path integration with multiple importance sampling.
- Standard Surface PBR materials; physically based BSDFs.
- Correlated multi-jittered and low-discrepancy sampling.
- Realistic sky model, environment lighting and area lights.
- HDR denoise input channels: beauty, albedo, normals.
- Tonemapping, bloom, optional chromatic aberration.
- OBJ/glTF scene ingestion and progressive accumulation.

## Vendor separation
- Default **MTB LSR CPU reference**: no CUDA/OptiX dependency.
- Default **MTB LSR DirectX 12 renderer**: AMD-friendly, DXR/compute optional as separately implemented and capability-gated.
- **Fredholm/OptiX**: optional NVIDIA-only adapter; do not report installed, available, or tested until separately compiled and evaluated on compatible hardware with matching SDK and redistributable terms.
- Third-party dependencies/submodules have independent licenses; review each before packaging.
- If any upstream code is copied in the future, retain its MIT license and copyright notice. No Fredholm code copied by this change.

## Implemented integration boundary
- WindowsNext/Source/Core/lsr_render_features.hpp is an original, generic feature contract independent of CUDA/OptiX.
- WindowsNext/Tests/lsr_render_features_test.cpp validates sensible provider options and avoids advertising optional providers as available.
- Added WindowsNext CTest registration.
No raytracing GPU backend, denoiser or material implementation is falsely claimed by this review.
