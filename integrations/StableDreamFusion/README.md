# Stable DreamFusion — optional research provider
Upstream: https://github.com/ashawkey/stable-dreamfusion
Reviewed: 2026-12-12. Repository license: Apache-2.0. **Third-party Stable Diffusion, DeepFloyd IF, Zero123, Omnidata and other checkpoints/dependencies have separate licenses and access conditions**; the repository's Apache license does not grant rights to all those resources.

Text-to-3D pipeline using Stable Diffusion guidance and NeRF/Instant-NGP backbones; image-conditioned 3D uses Zero123 and optional image preprocessing. Exports OBJ/MTL/PNG via `python main.py --workspace trial -O --test --save_mesh` (requires pretrained workspace and dependencies). Training/inference is expensive, not a simple fast image-to-mesh REST endpoint. Upstream notes work-in-progress quality and tested Ubuntu 22/Torch/CUDA on NVIDIA V100, with optional Taichi backend to avoid compiling CUDA for one backbone; **AMD Windows, XDNA NPU and real-time operation are unverified**.

MTB mapping: optional provider `StableDreamFusion` for TextToMesh and ImageToMesh via explicit, separately installed local worker, staged OBJ import and geometry review before AssetDatabase commit. No repository source or models are bundled; disabled by default. Registry license = Unknown pending all model/checkpoint rights. No network downloads without opt-in.
