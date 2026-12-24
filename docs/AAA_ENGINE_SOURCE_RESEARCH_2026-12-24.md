# MTBStudioX Pro — AAA Engine Research and Source Candidate Register

Date: 2026-12-24  
Status: Research register only. No third-party source has been copied, vendored, linked or enabled by this document.

## Decision rule

MTBStudioX Pro remains an original, modular product. Reuse a library only after checking the exact release's licence files, transitive dependencies, platform support, build footprint, export obligations and measured compatibility with Windows/Linux and the AMD-first, zero-CUDA policy. Keep source provenance and SPDX identifiers per component. Do not assume a repository's top-level licence covers every SDK binary, sample, codec or optional module.

## High-value candidates

| Area | Candidate and source | Licence / caution | Potential use in MTB |
|---|---|---|---|
| Modular real-time engine reference | [Open 3D Engine](https://github.com/o3de/o3de) | Apache-2.0 repository; inspect each Gem and bundled dependency. Full engine is large and should not be imported wholesale. | Study modular Gems, asset processing, PBR/Atom renderer, animation integration, Recast navigation and networking. Reuse small isolated components only after compatibility and licence review. |
| Rigid-body physics | [Jolt Physics](https://github.com/jrouwe/JoltPhysics) | MIT. Verify the exact commit and included third-party notices. | Benchmark broadphase, island building, constraints, CCD, multithreaded job scheduling and collision queries against MTBX. Prefer adapter experiments over replacing deterministic MTBX without parity evidence. |
| AMD rendering effects | [AMD FidelityFX SDK](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK) and [GPUOpen manuals](https://gpuopen.com/manuals/fidelityfx_sdk/getting-started/index/) | The SDK's current licence file states binary-form redistribution as the default for files not specifically excepted, and prohibits reverse engineering; do not treat the repository as MIT/permissively reusable source. Check the exact effect/file exception and obtain legal approval before use or redistribution. | Evaluate CACAO, denoising, SSSR, CAS, downsampling, FSR upscaling/frame generation, VRS and GPU breadcrumbs. DX12/Vulkan paths are relevant; benchmark on Radeon 890M and retain CPU/compatible fallbacks. |
| Scene interchange and streaming | [OpenUSD](https://github.com/PixarAnimationStudios/OpenUSD) | Current OpenUSD uses the Tomorrow Open Source Technology License (TOST) 1.0, a renamed modified-Apache-2.0 licence with a trademark-section change. Do not label it standard Apache-2.0; audit the exact release and third-party notices. | Scene graph, time-sampled data, composition, variants, references, large-scene interchange and cross-studio asset round-tripping. Use as an interchange boundary, not a forced replacement of Project V9. |
| Colour management | [OpenColorIO](https://github.com/AcademySoftwareFoundation/OpenColorIO) | BSD-3-Clause. Preserve notices. | Consistent scene-linear/display transforms across Video, Film, Animation and Rendering; validate Rec.709, HDR10/PQ and Rec.2020 workflows. |
| HDR image interchange | [OpenEXR](https://github.com/AcademySoftwareFoundation/openexr) | BSD-3-Clause. Preserve notices. | Multi-channel, high-dynamic-range image sequences, render passes and compositing interchange. |
| Non-linear video/audio timeline framework | [MLT Framework](https://github.com/mltframework/mlt) | The MLT framework core is LGPL-2.1; the melt/melted applications are GPL-2, and individual modules/plugins can carry different licences. Audit each enabled module and executable separately. | Study multitrack timelines, filters, transitions, keyframes, time remapping, audio mixing, GPU processing and render graph design. Avoid GPL modules in a closed-source redistributable unless the product's legal model explicitly permits them. |
| Media codec and mux/demux layer | [FFmpeg](https://ffmpeg.org/) | LGPL/GPL configuration varies with build flags and enabled codecs; patent and codec rights are separate from copyright licence. The existing MTB release review already identified a CUDA/NVENC/NVDEC-enabled GPL build as unacceptable for the current zero-CUDA release policy. | Use a deliberately configured, audited CPU/AMD-compatible build. Generate a feature and licence manifest; fail release if CUDA/NVIDIA components or unapproved GPL components are present. |

## Algorithm families to benchmark

### Rendering
- Physically based BRDF/BSDF shading; clustered/forward+ and deferred light culling.
- Reversed-Z depth, cascaded/virtual shadowing, temporal anti-aliasing and motion-vector validation.
- Screen-space and ray-traced reflections; denoising; reservoir-based spatio-temporal importance resampling (ReSTIR) where the memory/latency budget justifies it.
- Meshlet/cluster culling, hierarchical-Z occlusion, GPU-driven indirect draws and LOD selection.
- Temporal super-resolution and optical-flow frame generation; compare image quality, ghosting, latency and power, not FPS alone.
- HDR scene-linear rendering, exposure, tone mapping and display transforms.

### Character, animation and stages
- Linear blend skinning baseline plus dual-quaternion skinning where twist deformation benefits.
- Two-bone/full-body IK, FABRIK/CCD alternatives, joint limits, pose-space deformation, motion matching and animation graph blending.
- Retargeting with rest-pose calibration, contact-aware foot planting and deformation QA.
- BVH/SAH acceleration structures, navmesh generation, hierarchical pathfinding, streamed world partitioning and terrain LOD.
- Mesh validation, retopology/LOD generation, UV/material validation and asset dependency graphs.

### Physics and simulation
- Broadphase sweep-and-prune or dynamic AABB trees; narrowphase SAT/GJK/EPA where appropriate.
- Sequential impulse constraints, warm starting, CCD and fixed-step accumulation.
- XPBD for cloth/soft-body constraints; deterministic replay and bounded solver iteration.
- Benchmark stability, determinism, CPU time and memory against existing MTBX before adopting alternatives.

### Video, film and music
- Frame-accurate timeline scheduling, rational time bases, colour-managed compositing, optical flow and scene-change detection.
- Resampling, oversampling, dynamics processing, equalisation, convolution, limiter/true-peak analysis and spatial audio.
- Measure latency, sync error, clipping, loudness, image differences and export round-trip integrity.

### Hybrid Intelligence
- Retrieval with provenance-aware ranking (BM25 plus optional vector/hybrid retrieval).
- Evidence ledger, reproducible benchmark harness, algorithm versioning, regression comparisons and failure lessons.
- Native-first routing, optional local model specialists, external providers only with explicit permission.
- Sandboxed experiments with resource limits, output capture, cancellation, approval and rollback.
- Keep durable knowledge, executable code and approved training datasets as separate stores.

## Required adoption workflow

1. Record source URL, exact commit/tag, download hash, SPDX licence and all third-party notices.
2. Check platform/API support, C++ standard, dependencies, binary size and AMD 32 GB UMA memory budget.
3. Build a small isolated adapter or benchmark; do not fork/replace an entire engine.
4. Compare against the existing MTB implementation using correctness parity and target-hardware benchmarks.
5. Run strict compiler warnings, unit tests, sanitizers where available, deterministic/repeatability tests and asset/media regression tests.
6. Preserve failure reasons and measured limitations in Hybrid Intelligence.
7. Promote only after licence review, target compatibility, quality evidence and explicit production approval.

## Current evidence gaps

- The source candidates above are research leads, not approved dependencies or completed integrations.
- No AAA quality claim is made from a library's marketing description.
- Every selected engine profile must pass the corresponding evidence gates in experiment_aaa_quality_rubric.hpp on the exact build and target hardware.
- The six-hour acceleration window is not proof of six-hour product completion. Full product readiness requires integrated builds, end-to-end tests, performance captures, artist review and release-package audit.

## Instructions for MTB Hybrid Intelligence

When a user asks whether an engine is AAA-ready, the AI must:

1. Identify the exact engine domain, selected game/creative profile, target platform, hardware and source/build revision.
2. Load the matching requirements from the shared AAA rubric; do not apply unrelated studio gates to a single-engine task, but always include SharedCore gates.
3. Inspect current source, tests, integration points, build registration, runtime wiring and existing benchmark evidence before proposing a replacement.
4. Separate implemented code, compiled code, passing tests, runtime-verified behaviour, artist-reviewed output and release-packaged behaviour. These are different evidence levels.
5. For each missing gate, state the exact missing implementation or evidence. Do not infer success from a file existing, a PR being mergeable, or a test being written.
6. Search for existing algorithms and compatible libraries first. Record exact version/commit, source URL, SPDX licence, notices, dependencies, target API, memory cost and benchmark results.
7. Prefer a small adapter/experiment over importing or replacing a whole engine. Keep the existing MTB implementation as baseline until correctness parity and target-hardware measurements support change.
8. Preserve failed experiments as lessons with their conditions and evidence. Never promote estimated results to measured results.
9. For visual/audio quality, require automated metrics plus human review. Objective metrics do not replace artistic judgement.
10. Return a gate-by-gate readiness report and a concrete next repair list. Never invent a percentage or claim "AAA complete" while any required gate is missing, failed or inconclusive.

The AI should route research by domain: Game/Rendering/Physics; Character/Anime/Animation; Stage/Asset Pipeline; Video/Film; Music/Audio; Hybrid AI; Export/Platform. SharedCore reliability, save/reopen integrity and provenance/licensing remain mandatory for all release profiles.

## 2026-12-25 candidate review: meshoptimizer v1.3

- Upstream release: https://github.com/zeux/meshoptimizer/releases/tag/v1.3 (signed commit abbreviated `9e1f07b` in release metadata). Tagged top-level MIT licence inspected at https://github.com/zeux/meshoptimizer/blob/v1.3/LICENSE.md; licence blob `468827f4b86ef754465396a9e163db25af406626`, copyright Arseny Kapoulkine 2016–2026.
- Candidate only: CPU-side meshlet/cluster construction, vertex-cache optimization and simplification for existing asset/LOD pipeline. Existing MTB implementation must be located and benchmarked before any dependency is selected. Do not use experimental voxel remeshing to replace rigged or artist-authored topology without attribute/deformation preservation evidence.
- No code reused. Full commit pin, individual source-file and transitive-dependency notice audit remain required before reuse; gltfpack and optional compression dependencies are not approved by the top-level licence alone.
- Proposed comparison: valid indices, preserved material/skin/morph attributes and bounds, geometric deviation and image review, CPU time, peak UMA allocation and target GPU frame-time distributions on identical assets; Windows/Linux and CPU-only path, no CUDA. Keep results separate from reference knowledge and training data; no measurements yet.

### Follow-up source-level check (sprint pass 2, 25 Dec Perth)

- Exact tag resolution: `zeux/meshoptimizer@v1.3` => commit `9e1f07b159d3cb777f1c67ed31fc11fd117986f4` (release 1.3).
- Inspected candidate component: [src/simplifier.cpp](https://github.com/zeux/meshoptimizer/blob/9e1f07b159d3cb777f1c67ed31fc11fd117986f4/src/simplifier.cpp), blob `85c502524f439be82198dc451caba27a62b720de`. It points to [src/meshoptimizer.h](https://github.com/zeux/meshoptimizer/blob/9e1f07b159d3cb777f1c67ed31fc11fd117986f4/src/meshoptimizer.h), blob `ff69785b52cc5ee481315925787546d9deeb30d8`, which explicitly identifies version 1.3 and contains the MIT notice. The tagged root licence blob is `468827f4b86ef754465396a9e163db25af406626`. The component references Garland/Heckbert quadric error metrics and Hoppe appearance-attribute quadrics; candidate for attribute-aware LOD simplification, not a production replacement.
- This confirms the licence notice of the inspected component and header, **not** every source file, optional tool or dependency. No code copied; no new third-party component selected. Before any reuse, audit all compiled transitive units and preserve notices; establish correctness and deformation/material/UV tolerances against MTB's recovered existing LOD path, then measure CPU cost and Radeon 890M 32 GB UMA residency/frame timings. No measured performance or visual review exists for this candidate here.

## 2026-12-25 evidence trust boundary follow-up

- Existing experiment ledger and Windows SHA-256 output collector inspected; do not create a second learning store. The ledger records experiment findings and captured-output digests, not release attestations or physical target identity. A matching record ID, digest or self-reported pass is not sufficient to authenticate a release gate.
- Reference-only candidate: [SLSA v1.1 artifact verification](https://slsa.dev/spec/v1.1/verifying-artifacts) and [requirements](https://slsa.dev/spec/v1.1/requirements). Use artifact digest, trusted builder identity, independently verified provenance and expected build parameters as future design inputs; no SLSA implementation or external code imported, no SLSA compliance claimed. Exact source/licence audit required before any reuse.
- The existing rubric now accepts an application-owned verifier of the complete assessment, including target/build, gate, outcome and reference set. No verifier means inconclusive, not release-ready. False/throwing verification fails closed. Tests use synthetic fixture verifiers; no production trusted artifact resolver, signature verification, actual threshold evaluation or model training is claimed. Never expose verifier authority to model-generated data.
- Main revision 03f5f9bcae5661388719679c00b8e2ffe42bd94b still pins the same FFmpeg 9.1 Essentials bundle in protected Editor/bundle_ffmpeg.cmake (prior exact package had CUDA-enabled flags). [FFmpeg legal guidance](https://www.ffmpeg.org/legal.html) confirms configuration-dependent licence; [filters documentation](https://www.ffmpeg.org/ffmpeg-filters.html) notes automatic CUDA detection. A candidate replacement must explicitly disable autodetection/NVIDIA components, preserve CPU and AMD paths and undergo complete component/codec licence and clean-install/export verification. No replacement built or imported here.

## Independent gate snapshot binding (25 Dec 2026)

- Recovered existing Windows experiment ledger and main Patch 15 evidence retrieval (src/evidence_retrieval.cpp blob 9313a53e62a772d24c456c4a0b3f4b1063451256 at 03f5f9bcae5661388719679c00b8e2ffe42bd94b). These retrieve historical learning, not authenticated release gate decisions; do not promote their records directly or build another learning store.
- Reference-only: [in-toto Attestation Framework v1.2.0 Statement specification](https://github.com/in-toto/attestation/blob/df02077bf97218a8860a5c534eff1f1381f56984/spec/v1/statement.md), exact commit df02077bf97218a8860a5c534eff1f1381f56984, statement blob 630f773cb530fe5989fe2dbc30e7f73239cd943a; tagged root Apache-2.0 notice inspected, blob 702a3365c0666d8dd0658820ebaa157e7c2f5c27. [SLSA v1.2 verification](https://slsa.dev/spec/v1.2/verifying-artifacts) is the approved current reference. No code or specification text imported, no dependency approved; per-component/transitive notices and actual verifier implementation must be audited before reuse.
- Existing rubric callback now has a bounded adapter for independently resolved complete gate snapshots. The resolver receives the profile and requirement, never the submitted claim. Exact profile/target/revision/gate/outcome and evidence multiset must match, preventing replay or kind/outcome relabeling; 256 evidence records per adapter call maximum. Snapshot authority must independently verify artifact identity, signature/trust root and acceptance thresholds. No production resolver, authenticated signature verification, model training or AAA certification is claimed. Tests use synthetic snapshots only. Knowledge, code and training data remain separate.

## Full profile scope binding and attestation candidate (25 Dec 2026)

- The existing trusted gate adapter previously matched profile ID, target and revision but not the required domain set. A claimant could narrow a full release to a subset under the same ID and replay the authority's selected gates. The adapter now requires independently resolved scope; a canonical 32-bit mask (14 domains, SharedCore implicit) validates and compares the set without sorting or allocating. Missing/invalid scope is rejected. The evaluator uses the same mask and prompts distinguish build provenance from actual acceptance evidence. No production authority or signatures are implemented by this change.
- Reference-only candidate: GitHub CLI v2.102.0, exact commit [fc4b137cdef0a6bd28fd461b7cf9c84a5812a8cd](https://github.com/cli/cli/tree/fc4b137cdef0a6bd28fd461b7cf9c84a5812a8cd). Inspected [verify.go](https://github.com/cli/cli/blob/fc4b137cdef0a6bd28fd461b7cf9c84a5812a8cd/pkg/cmd/attestation/verify/verify.go), blob 120f94d65889a26e5f7926fbe9fead9095b2cc6b, and root MIT LICENSE blob b6a58a9572cbd7e4550f8205a9c4fd199cd442f2. No separate file notice in the inspected source header; imported Go modules and transitive notices not audited. No code, binary or dependency reused. The [signer workflow prefix advisory](https://github.com/cli/cli/security/advisories/GHSA-wjmr-j3rp-mh2g) identifies v2.51.0–v2.101.0 as affected and v2.102.0 as patched; this is a minimum candidate version, not a complete security clearance. The [CLI verification manual](https://cli.github.com/manual/gh_attestation_verify) documents source-digest and signer identity controls; [SLSA v1.2](https://slsa.dev/spec/v1.2/verifying-artifacts) requires digest/signature/expectations verification. Use exact trusted workflow identity and source revision, not prefix matching or arbitrary predicate claims. Actual signed build/test/human-review artifacts, trusted roots, separate gate threshold evaluation, per-component dependency audit and authorized integration remain prerequisites. No protected CI changes.

## Canonical criterion verification — 25 Dec 2026

- Rechecked the existing GitHub CLI v2.102.0 candidate at commit fc4b137cdef0a6bd28fd461b7cf9c84a5812a8cd: verify.go blob 120f94d65889a26e5f7926fbe9fead9095b2cc6b and MIT LICENSE blob b6a58a9572cbd7e4550f8205a9c4fd199cd442f2 unchanged. The [GitHub artifact attestation guidance](https://docs.github.com/en/actions/concepts/security/artifact-attestations) explicitly distinguishes provenance from assurance of quality/security. The CLI verifies actor and predicate identity; the application still must evaluate the actual registered gate. Transitive license audit and signed production evidence remain outstanding. No source or binary imported.
- Direct bound-verifier calls must validate profile identity, registered gate key/domain/acceptance/policy/criticality, outcome and required evidence types before invoking the independent resolver. A resolver exception returns false. The resolver receives the canonical registry criterion, never the claimant's modified version. These checks complement the evaluator; neither authenticates production artifacts without an independently trusted authority.


### Final sprint pass — 25 Dec 2026 (Perth)

- Rechecked [GitHub CLI v2.102.0](https://github.com/cli/cli/tree/fc4b137cdef0a6bd28fd461b7cf9c84a5812a8cd) at commit `fc4b137cdef0a6bd28fd461b7cf9c84a5812a8cd`: `pkg/cmd/attestation/verify/verify.go` blob `120f94d65889a26e5f7926fbe9fead9095b2cc6b`, MIT root licence blob `b6a58a9572cbd7e4550f8205a9c4fd199cd442f2`. The [official verification manual](https://cli.github.com/manual/gh_attestation_verify) requires verification of actor identity and predicate type, recommends pinning signer workflow, and defaults to SLSA provenance. No CLI source, binary or Go dependency imported. Component and transitive licence audit, verifier version pin, approved trust roots and genuine signed test artifacts are still required for adoption. A successful attestation is not an acceptance test or artist review.
- Existing evaluator now shares its 256-record evidence ceiling across both custom-verifier and bound-resolver paths, refusing oversized input before verification instead of truncating it. Prompt review routing recognizes release-ready/production-ready phrasing, explicit whole-build/all-domain requests, and existing MTBX/MTB LSR names. Existing focused and registered smoke tests exercise these paths; no separate system or model training added.
- Consolidation boundary: draft #293 remains stacked on #291, not a production release. Main `03f5f9bcae5661388719679c00b8e2ffe42bd94b`, Claude `b8deffa12e2492c52ca365b15210301c83bd3064`, integration `c525bfe570a0938e4f36443416606532f9516f24` and `codex/windows-integrated` `ac29402fc8f2a5c092c55ddd17db0beb33529528` are distinct builds. Prior exact #293 head `90343bd7e6bba669ad07251f434395de655f43fd` passed Windows smoke run 51658623084 (47/47, 0.96s), but 940 main commits remain outside that stack; no cross-revision evidence promotion. Integration handoff reports Linux 390/390 and Windows 413/413 and 313/313 on its own branch; Windows regression/smoke job success checked, not native Radeon hardware evidence.
- Production handoff: use approved build owner to consolidate the existing stack with the newer integration branch without replacing shared UMA, physics or media paths. Register the existing dedicated rubric test with the CMake owner. Implement the existing resolver's application-owned authority using authenticated artifacts plus recorded outcome and measured criterion thresholds; keep model/learning ledger references separate. No claim of production authority wiring or AAA release acceptance. The protected main FFmpeg bundle pin remains unchanged (blob `2e1e251a2d61b38f78b9c777bfb87de58c028ea8`); prior artifact failed zero-CUDA policy. Owner must verify a replacement with CPU/AMD parity and licence/codec obligations, not simply remove the helper. All 33 full-product gates across the 14 domains need exact target/build evidence, including target GPU/UMA workloads, visual/audio review, clean installation/export and full provenance.
