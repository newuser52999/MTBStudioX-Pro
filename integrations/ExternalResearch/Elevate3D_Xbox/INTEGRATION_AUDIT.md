# Elevate3D and Xbox development source audit
Date: 2026-12-12
Target: MTBStudioX Pro, WindowsNext, standalone asset pipeline. Research record only, not runtime installation.

## Elevate3D
Source: https://github.com/ryunuri/Elevate3D
License: root LICENSE MIT (Copyright 2025 Nuri Ryu). Copy notice and license if copying any substantial source.
Purpose: low-quality 3D mesh texture and geometry refinement via view-based FLUX HFS-SDEdit and reconstruction.
Documented tested environment: Linux, NVIDIA A6000, CUDA 12+, recommended >=48GB GPU RAM, Python 3.10+, external model checkpoints and PoissonRecon.
Decision: **Optional offline-capable external provider**, disabled by default; do not merge FLUX/Python/CUDA dependencies into native WindowsNext app or assume AMD support. Do not claim ready until executable runner, required licenses and compatible hardware are verified.
Suggested boundary: staged GLB/OBJ input (locally owned/original) -> isolated local worker, with user opt-in and explicit resource requirements -> separately reviewed GLB/OBJ output; never mutate input; verify license of every model/checkpoint/dependency independently.
Test gates: source/checkpoint provenance; exact reproducible environment; input/target validation; optional adapter availability; sandboxed output; GPU memory and shutdown; mesh round-trip, textures, finite normals, geometry consistency, failure rollback.

## Xbox
Topic: https://github.com/topics/xbox-development
Candidate: https://github.com/Daniele-Cangi/xcp-xbox
License: Apache-2.0 (root LICENSE); preserve notices if copying code.
XCP supplies separate Windows PC -> Xbox Series X Developer Mode validation and workload execution, with evidentiary results; reconstructed packages explicitly NOT_TESTED_ON_XBOX until independent hardware proof.
Decision: research **Xbox developer test/verification adapter**, optional and disconnected until supported API/packaging contract verified. Never ship XCP or its worker as part of exported games without separate suitability and platform agreement review.
Useful practices: capability admission, explicit provenance, execution/test distinction, structured failure evidence, bounded worker, no uncontrolled device access.
Candidate https://github.com/xanstomper/nemu is GPL-3.0 Nintendo Switch emulator; not selected for direct incorporation into proprietary MTBStudioX Pro; emulator functions irrelevant to game creator export workflow.
Xbox Developer Mode/UWP testing is not the same as commercial retail Xbox distribution. For retail Xbox export, obtain appropriate platform developer access/SDK and comply with certification and publishing rules.

## Integration ordering
1. Finish native WindowsNext build and CTest on Windows, then prioritize deploy/test target.
2. Separate asset refinement provider registration from installation and execution. Default DISABLED.
3. Add console export/test target metadata and verification log contract, no unverifiable 'Xbox ready' badge.
4. Obtain proper development hardware/SDK before testing or claiming Xbox support.

No code from the researched repositories was copied by this audit. No third-party model weights installed; no native build or console execution performed.
