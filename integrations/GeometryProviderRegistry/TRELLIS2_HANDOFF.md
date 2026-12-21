# TRELLIS.2 / Hunyuan3D 2.1 selective reuse — 21 Dec 2026 Perth

## Scope and provenance
Base: newuser52999/MTBStudioX-Pro claude-physics-development
5e958fceb0591ec49180c485e113de1f3e6fb81f. Checked Issue #14 (189 comments,
latest page includes independent NitroFusion2, RelayVSR, duplicate auditor and
racing passes), full physics and graphics-reconcile trees, open PRs (through
#100), PARALLEL_WORK and BUILD_CHECKLIST. The existing provider.hpp blob
3f22936d0223dc1d7f02d14aa2874b48c5e86104 also matches main,
codex/windows-integrated, work/four-engine-completion and graphics-reconcile
222f1417d3f96eb9b3ab9132f20471efd2e58f85. No duplicate provider registry.
Existing physics-head Windows fast/smoke workflow successes are baseline
only, not verification of this candidate.

Microsoft source: https://github.com/microsoft/TRELLIS.2/tree/75fbf0183001ed9876c8dbb35de6b68552ee08bd/o-voxel
Pinned filter_neighbor.cpp blob 3af406eb5f5ae5a54fa7a572c601322a0c72e577.
Root LICENSE blob 79656060de00aa4659ad2c276d5be8830664d544; exact original
notice in TRELLIS2_MIT_LICENSE.txt. Both fetched from the pinned commit and
Git blob hashes verified locally. Model card:
https://huggingface.co/microsoft/TRELLIS.2-4B (MIT; official NVIDIA/Linux,
24GB GPU memory, CUDA dependencies). No model weights downloaded.
The 4B inference stack and dependencies are not approved or ported.

Tencent source: https://github.com/Tencent-Hunyuan/Hunyuan3D-2.1
Community license blob 40add23d41f73047640976aa7c8ac69b7b7776fb, excludes EU,
UK, South Korea; distribution and use terms, additional >1M MAU license
condition, model improvement restrictions. Model card:
https://huggingface.co/tencent/Hunyuan3D-2.1 (community license).
No Tencent model, source code or derived outputs copied; no redistribution
or runtime integration proposed. Older Hunyuan3D-2 registry entry unchanged.

## New bounded component
sparse_attribute_delta.hpp adapts the upstream seven-neighbor byte delta
predictor while eliminating its dense resolution-cubed buffer and Torch/CUDA
dependency. The caller supplies sorted, unique occupied xyz keys and exactly
one opaque byte attribute row per key. The upstream neighbor choice is
preserved; both directions are reversible modulo 256. This is NOT a
.vxz reader/writer, Morton ordering, voxelizer, texture baker, compression
codec, PBR color transform, mesh generator or AI model.

MTB packed keys match the existing Tripo V17 sparse_voxels.hpp
(x<<20)|(y<<10)|z). Recovered V17 archive SHA-256
a6c41034fa60eddcc608696f184df20d8d1a471943f04b76a403434e57eaf819;
exact header SHA-256 f716168a2796c024b2cb92864d0e3327dc20aad0dfcde87ebb25c0b1c7fd5a6a.
No duplicate voxel builder, mesh solver, registry, UMA ledger or import store.

Bounds: 1..1024 resolution (NOT 1536), at most 1,048,576 occupied voxels,
1..16 byte channels, at most 16 MiB per attribute stream. No internal heap
allocation, O(N log N * 7 + N*C) time, O(1) auxiliary space, exact in-place
operation; partial input/output overlap or output overlap with keys rejected.
Unknown mode, malformed/duplicate/unsorted keys, oversize and mismatched
buffers rejected before any output mutation. Key/row association MUST be
established upstream (never sort keys without reordering their rows). The
byte estimator is not allocation admission. Before preparing inputs/output,
existing centralized UMA owner must reserve all simultaneously live buffers,
including key array and caller-owned allocation overhead. No runtime from
this header is wired or automatically invoked.

Existing provider catalogue now appends Trellis2 and Hunyuan3D21 without
renumbering older IDs. Each has ImageToMesh and MeshTexture capability
candidates marked Unknown (product-level license clearance absent), installed,
ready, CPU and GPU all false. The existing choose() denies them even with
generic opt-in and approval; Hunyuan 2.1 needs distinct territory-aware
policy and legal clearance, TRELLIS.2 needs full checkpoint/dependency review
and an actual AMD/CPU backend before enabling. Do not misrepresent candidates
as supported inference providers.

## Actual local verification, GCC 14.2 (Linux)
- C++20 strict -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion -Wshadow
  -Werror: sparse_attribute_delta_test.cpp PASS 4025 checks.
- C++20 same strict flags -O1 -g -DNDEBUG -fsanitize=address,undefined
  -fno-omit-frame-pointer: PASS 4025 checks (ASAN_OPTIONS=detect_leaks=0;
  leak certification not attempted).
- Existing five C++17 test executables manually compiled and ran with
  -O2 -Wall -Wextra -Wpedantic -Werror; all five PASS (asserts active).
- Local cross-probe against exact recovered Tripo V17 sparse_voxels.hpp:
  PASS on unsorted/duplicate source coordinates, 1024 resolution boundary,
  resulting four canonical keys and in-place round trip.
- 300 deterministic randomized small-grid dense-reference fixtures, 128
  neighbor occupancy combinations, invalid shape/key/alias refusal,
  1024-resolution sparse boundary, registry fail-closed dispatch.
- No CMake/CTest (CMake missing), MSVC, real Windows app, hardware, model
  inference, native HIP/ROCm/NPU or AMD 32GB UMA trials in this pass.

## Handoff
Keep models disabled; existing GeometryProviderRegistry worker and staging
flow remain the authority. Integrate only after validated voxel attribute
association, shared UMA admission, cancellation/work limits, end-to-end
output validation (GLB container check alone is inadequate) and actual
AssetDatabase preview/approval. Reuse existing native mesh/skin/physics and
LSR/PBR paths. Claude owns AppShell, CMake/CI and Windows build wiring;
register the new independent C++20 test if adopting. Leave project v9,
five studios, six profiles and nine controllers unchanged. No new dependencies,
paid service, remote model downloads, CUDA or installer change.

## Phase 2 — sparse dual-grid adjacency and material-row matching (21 Dec Perth)
Continues draft PR #102 from head 6b3baa7bc51674c7e52c542e3d9507c046e38a12.
Physics base unchanged; Issue #14 latest comments checked (Janus #101 remains
a separate image-preparation pass); no new matching PR #102 runs returned.
Tripo V17 occupancy/surface/topology helpers remain authoritative. Existing
surface selection and topology validation are NOT duplicate implementations
of the new quad adjacency step.

- `sparse_grid_keys.hpp`: shares sorted unique key validation, packed
  coordinate bounds, existing 1M occupancy cap, and overlap checking with the
  prior delta component. The prior public delta API is unchanged.
- `sparse_dual_grid.hpp`: adapts the axis-specific four-corner cyclic offset
  ordering from the pinned Microsoft source
  `o-voxel/o_voxel/convert/flexible_dual_grid.py`, blob
  7cf1397e58e42b9d66b2230f5b3d55fee708514d, SHA-256
  112bd474d580f279ac196129f7989df6fdafa7ed7e08c350f2b386553e73e17d. The local file's blob was
  verified. Same MIT notice. Replaces GPU hashmap/tensor replication with
  bounded binary searches over existing packed xyz keys. Inputs: sorted
  unique keys and packed x/y/z intersection bits (0..7).
  Count and emit APIs return requested/emitted/missing counts. One quad
  per complete marked neighborhood; missing/out-of-domain corners are
  explicitly counted and omitted, never wrapped. Row indices point to
  the original dual-vertex stream; order deterministic. No inferred
  outward orientation, vertices, fitting/QEF, triangulation, normal
  generation, or watertight/manifold certification. Caller must resolve
  winding from real intersection orientation, and use actual existing
  mesh validation/repair. Max three quads per voxel; size helper does not
  reserve memory. No heap allocation; O(N log N) time, O(1) scratch.
- `sparse_material_rows.hpp`: independent O(N+M) checked linear merge
  against separately sorted material keys. Upstream example
  `o-voxel/examples/mesh2ovox.py`, blob
  54d0c9b9d94941bd3d6854002264d636f64a1338 (verified), sorts geometry
  and material streams independently without an explicit equality check.
  Our default exact-match mode rejects missing/extra rows; explicit
  allow-extra policy permits a geometry subset and emits source row
  indices. Missing geometry is always rejected; duplicates, bad keys,
  insufficient storage, overlaps and wrong modes are rejected before
  modifying output. Caller associates/reorders actual PBR rows first;
  this is not baking or a texture generator.


Actual GCC 14.2 Linux checks:
- New sparse_dual_grid_test.cpp 8,733 checks, including 256 exhaustive
  cube occupancy masks, 500 randomized dense-oracle grid fixtures,
  500 material-join fixtures, transactional failure/alias/capacity,
  missing neighbors, 1024 boundary (only four occupied rows).
  Strict Release/NDEBUG, Debug and ASan/UBSan all PASS.
- Existing five standalone strict C++17 regression executables all PASS again.
- Prior sparse_attribute_delta_test.cpp 4,025 checks PASS each across
  the same three modes after common key validation refactor.
- ASAN_OPTIONS=detect_leaks=0, no leak certification.
- Exact recovered Tripo V17 sparse_voxels.hpp cross-probe PASS:
  build_voxels -> material row match -> in-place delta roundtrip ->
  dual-grid quad lookup, source material row preserved.
- No CMake, CTest, Windows, native AMD hardware, model or real asset
  export verification. No full inference stack; no Tencent code.
  Both providers remain disabled. No installer/format/CI/UI edits.

Claude: consider this isolated C++20 source and focused test alongside
the first test. Reserve through the actual shared UMA owner BEFORE
allocating key, flag, material, quad, triangle and vertex storage.
Wire only after actual vertex/attribute stream contracts, known
orientation and validated import path are confirmed. No alternate
voxel builder, ledger, model runner or persistent asset store.
