# ForMesh3D — optional 3D asset integration reference

- Upstream: https://github.com/Silentzx2/ForMesh3D
- Project: MTBStudioX Pro (optional external 3D asset tool; NOT part of the required native runtime)
- Added: 2026-12-12
- Upstream source licence: Apache-2.0 (copyright 2026 ForMesh 3D); external model weights, datasets and third-party assets have separate terms. See https://github.com/Silentzx2/ForMesh3D/blob/main/LICENSE .
- No upstream code, models, weights, or binaries are vendored here.
- Status: integration reference only; API compatibility, build and full inference have NOT been tested.

## Candidate workflows
1. Image-to-3D mesh and textured mesh generation.
2. Retopology, UV unwrapping, PBR texturing and semantic segmentation.
3. Auto-rigging and motion synthesis for generated characters.
4. Mesh interchange through GLB/GLTF, OBJ and FBX where supported.
5. Imported assets should pass MTBStudioX Pro's own project AssetDatabase, provenance, versioning, preview-before-apply and undo/recovery checks.

## Integration design
Keep ForMesh3D in an opt-in provider adapter separate from MTBX physics, MTB LSR rendering, and existing native character/stage generators. Use a local service endpoint (ForMesh3D documentation lists http://localhost:7842/api/v1) only when the service is running and explicitly enabled; never require remote/cloud access. Discover the live OpenAPI schema before implementing requests. On failure or absence, preserve local editor operation and show provider-unavailable status. Record each imported asset's source, upstream version/model/checkpoint licence, transformations and output path. Never silently copy or overwrite an existing asset.

## Platform limitations
Upstream documents a Linux workstation/server, Python 3.10, and an NVIDIA CUDA/PyTorch GPU stack for full inference. Windows/AMD GPU and AMD NPU inference support is NOT verified. A separate Linux/NVIDIA machine running the local service may be an optional provider; do not describe that as native Windows/AMD support. The CPU setup is described for lightweight development, not full inference.

## Validation gates before activation
- Verify provider service and OpenAPI schema against pinned upstream commit.
- Confirm model-specific licensing and output usage rights before distribution.
- Test job submission, status polling, cancellation, export/import and failure recovery.
- Test file-size limits, format conversion and reject unsafe paths.
- Verify integration under Windows CMake target with provider OFF by default.
- Run MTBStudioX Pro project roundtrip and regression tests.

Source documentation: https://github.com/Silentzx2/ForMesh3D/blob/main/README.md
