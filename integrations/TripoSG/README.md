# TripoSG — optional image-to-3D provider
Upstream: https://github.com/VAST-AI-Research/TripoSG
Reviewed: 2026-12-12. Top-level repository MIT Copyright (c) 2025 VAST-AI-Research and contributors. **NOTICE lists BRIA RMBG-1.4 and Tencent Hunyuan/FlashVDM components under their separate restrictive licenses**; model weights also require independent review. Registry entry is Restricted and disabled by default. A user's approval of MTBStudioX Pro does not override these conditions.

Upstream documents `python -m scripts.inference_triposg --image-input IMAGE --output-path OUTPUT.glb` and optional `--faces 5000`. Scribble+prompt variant documented using `scripts.inference_triposg_scribble`. Requires CUDA-enabled GPU with >=8GB VRAM, PyTorch and downloaded model weights plus RMBG. Its scripts may auto-download weights; run offline and pin checkpoints in a separately provisioned sandbox. AMD Windows and NPU capability are not verified.

MTB integration: optional ImageToMesh backend in shared GeometryProviderRegistry. Generate only in an opt-in isolated worker, bound by memory/runtime/face-count budgets; validate GLB container AND internal glTF geometry/textures separately, then preview before user-approved import to AssetDatabase with model version/provenance. No source or checkpoints vendored. Commercial permissions and regional terms must be verified before enabling use.
