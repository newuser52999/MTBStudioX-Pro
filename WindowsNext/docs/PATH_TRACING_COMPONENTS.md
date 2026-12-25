# Path tracing: components, repair status and draft intake

Owner handoff of 20 Dec 2026. Google/Gemini path-tracing drafts are
consolidated **by functional component name**, never by module number
(Google reused numbers). Nothing from a draft counts as repository
implementation until it is in this repository, compiles in CI on Windows
and Linux, and passes its tests.

## Draft source available to Claude

| Source | In the repository? |
| --- | --- |
| Path Tracing Modules 1–10 (Gemini) | **No.** Not on any branch, not in issue #14, not on the Hugging Face dataset `mtbstudio1/studio` (checked 20 Dec 2026). Full text is in the ChatGPT/Gemini conversations only. |
| Modules 11–14 specifications | No (specifications only; source pending from Google). |
| Verification scripts, CTest parser, report generator, workflow template, v0.9.0-rc1 notes | No. Do **not** publish or tag v0.9.0-rc1. |

To repair a draft, commit its exact text unchanged to a review branch first
(e.g. `gemini-drafts/path-tracing-20261220`) so every repair is a reviewable
diff with provenance.

## Verified in-repository components (CPU reference)

These are original code, built to the critical repair list, and are the
baselines a draft must match before it can replace or extend them.

| Component | Header | Test | Repair-list items it settles |
| --- | --- | --- | --- |
| CPU reference path tracer | `Core/lsr_path_reference.hpp` | `lsr_path_reference_test` | Deterministic seeded sampling; Russian roulette after bounce 3 with survival clamp. |
| BVH acceleration structures | `Core/lsr_path_bvh.hpp` | `lsr_path_bvh_test` | Traversal equals brute force (6 soup sizes, 2,000 rays each, nearest and any-hit); transactional build and refit (NaN/inf/count change refused, previous tree kept and still correct); depth bounded (48) so the fixed traversal stack cannot overflow; refit recomputes every bound bottom-up; zero-direction slabs. |
| PBR materials | `Core/lsr_path_bsdf.hpp` (`PbrMaterial`, GGX) | `lsr_path_bsdf_test` | GGX D normalised; height-correlated Smith G2; visible-normal sampling; white furnace ≤ 1 over roughness 0.05–1, metallic 0–1, four angles; reciprocity; pdf() equals the sampled density. |
| Global illumination and MIS | `Core/lsr_path_bsdf.hpp` (`power_heuristic`, `SphereLight`, `estimate_direct`) | `lsr_path_bsdf_test` | Light-only, BSDF-only and MIS estimators converge to the analytic Lambert/sphere-light answer (1–3%); glossy estimators agree; weights sum to 1; zero pdf gets zero weight. |
| Dielectric (part of glass/water/refraction) | `Core/lsr_path_bsdf.hpp` (`fresnel_dielectric`, `refract`, `sample_dielectric`) | `lsr_path_bsdf_test` | Exact Fresnel; entering and exiting by sign of cos; TIR returns F = 1 and refract() refuses (no NaN direction); Snell; reversibility; Stokes symmetry; radiance scaled by 1/eta² entering and eta² exiting; reflection frequency equals Fresnel. |

Mutation check (20 Dec 2026): disabling TIR, dropping the 1/eta² scale,
removing the diffuse Fresnel weight, replacing G2 with 1, dropping the
lobe-selection probability from pdf(), swapping the power heuristic for a
wrong weight, removing t_max pruning and skipping inner-node refit each make
the tests fail. Removing the explicit zero-direction slab branch does not:
IEEE NaN comparisons happen to give the same answer, so that branch is
defensive.

**Not wired into the renderer.** These run on the CPU only. They do not
draw any frame in the app.

## Components still open (no verified implementation in the repository)

| Component | Repair-list items to check in the draft |
| --- | --- |
| DX12 DXR | Real BLAS/TLAS build, state object, shader table and DispatchRays; shaders compiled with DXC in CI; capability reported from the device, never simulated. |
| GPU acceleration structures | Scratch/result buffers budgeted in the shared UMA ledger once (no duplicate reservation); compaction after a completed fence only. |
| Temporal accumulation, motion vectors, denoising | Ping-pong history with bounded memory; history invalidated on resize, camera cut, disocclusion (depth/normal/motion rejection). |
| Dynamic resolution, quality scaling, FSR | Reuse `QualityGovernor` and MTB LSR Pro; FSR reported only from the FidelityFX runtime's provider query (`mtb_fidelityfx_upscaler.*`). Analytical DX12 temporal upscaler: TEMPORAL_UPSCALING.md. |
| GPU resource lifetime, UAV barriers, fences | Retirement keyed to real submitted and completed fence values; CPU/GPU execution exclusive per resource. |
| MTB LSR Pro integration harness | Frame timing from real timestamps; benchmark statistics over measured samples; CTest assertions that can fail; reports that never mark untested items passed. |
| AMD HIP / NPU detection | No CUDA requirement; HIP must not be rejected by CUDA detection rules. (No CUDA code exists in the repository.) |
| Adaptive sampling, shadows, reflections | Unbiasedness checked against the CPU reference above. |
| Modules 11–14 (glass/water, caustics, SSS/skin/hair/fur, volumetrics) | Source pending. Dielectric baseline above. |

Path-tracing draft coverage is 10 of 24 modules drafted (41.7%). This is
draft coverage, not production completion.
