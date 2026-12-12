# Magic123 — optional image-to-3D hybrid research adapter

Upstream: https://github.com/guochengqian/Magic123
Reviewed: 2026-12-12. Upstream repository Apache License 2.0. Magic123 is built on Stable DreamFusion, with 2D Stable Diffusion and 3D Zero123 guidance, optional MiDaS depth prediction and textual inversion. These external checkpoints and their dependencies have **separate licences**; the repo license is not a blanket commercial model/weights licence.

Upstream scripts: `python preprocess_image.py --path IMAGE` for depth/segmentation preflight. Two-stage NeRF/coarse + DMTet/fine pipeline, with `--save_mesh` exporting OBJ, MTL and image textures under training workspaces; rendered MP4 is only a preview. The README indicates approximately 40-minute coarse plus 20-minute fine training on an NVIDIA V100 32 GB, not a real-time tool. It says the original setup was tested on Ubuntu; CUDA extensions and toolkit/compiler matching are required. Windows instructions exist, but AMD GPUs, XDNA NPU and MTB LSR GPU compute integration remain unverified.

MTBStudioX Pro mapping:
- Register as optional `Magic123` / `ImageToMesh` in `GeometryProviderRegistry`, license=Unknown, installed=false, ready=false. No source/weights copied or installed and no automatic network/model download.
- Import user-owned single-image reference through safe project path; opt-in separately provisioned local Python/CUDA worker runs preprocessing and generation; ensure stable job IDs, cancellation, temp directory isolation, bounded resource/time budgets.
- Convert exported OBJ+MTL+textures using an independently verified converter into GLB; validate both GLB container and internal glTF graph, image/material sizes and mesh limits. Preview before AssetDatabase commit; originals preserved.
- Do not assume a documented stable API server; use an explicit sandboxed CLI worker contract if installed. Never claim this provider works on AMD Windows until tested.

Status: reference and registry integrated, production inference/CLI worker/OBJ conversion/Windows integration pending.
