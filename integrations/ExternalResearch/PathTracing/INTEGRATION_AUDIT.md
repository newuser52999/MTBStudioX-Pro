# MTB LSR path-tracing research audit — 2026-12-12

## Reviewed
- https://github.com/topics/path-tracing?l=c%23 (C# path tracing project discovery, not itself a reusable library)
- https://github.com/atharkes/raytracer (experimental C#/.NET/OpenTK path tracing workbench)
- Source inspected: README, BackwardsSampler, BoundingVolumeHierarchy, Fresnel, csproj, repository tree.

## Decision
**Use research concepts, do not copy source or import third-party dependencies.**
The upstream README explicitly says performance is not the primary goal. Its C#/.NET/OpenTK architecture is not drop-in compatible with our C++17/DirectX 12 rendering runtime. The GitHub repo reports no license and its tree contains no LICENSE file. Do not redistribute or translate upstream implementation without explicit permission.

## Relevant concepts for independent implementation
1. Path tracing on CPU as a deterministic reference, then GPU compute/DXR later.
2. Per-material albedo and emission, unbiased cosine-weighted diffuse sampling; avoid unsupported claims of unbiased output when truncating paths.
3. BVH and spatial acceleration after unit-tested primitive intersections.
4. Progressive sample accumulation, renderer controls, diagnostics, future optional denoiser.
5. Separate real-time raster preview from optional offline path-traced quality mode.

## Implemented in WindowsNext
- Source/Core/lsr_path_reference.hpp: original C++ reference for sphere intersection, nearest-hit lookup, seeded Monte Carlo diffuse bounce with roulette, small camera sample helper.
- Tests/lsr_path_reference_test.cpp: deterministic regression and geometry checks.
- CMake/CTest wiring; no upstream source copied, no OpenTK/.NET dependency.

## Explicit boundaries
CPU reference utility, **not** wired into the GUI or frame renderer yet; no BVH, GGX, temporal accumulation, denoising, HDR pipeline or actual DXR path tracing. This is a small foundation, not a complete production renderer. Optimize and validate scientifically before selecting path tracing as a project renderer.
