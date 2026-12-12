# AI Upscaling Models catalogue — licensing gate

Upstream: https://github.com/limitlesslab/AI-upscaling-models
Verified 2026-12-12 from README and LICENSE. Repository-level license: Creative Commons Attribution-NonCommercial-ShareAlike 4.0 (CC BY-NC-SA 4.0).

**Commercial restriction:** do NOT embed, redistribute, or select upstream models for commercial MTBStudioX Pro builds, paid games, films, video exports or commercial pipelines without a separately obtained commercial licence/permission. The listed model checkpoints, architecture modifications and ONNX exports are *not* assumed commercially licensed. Separate third-party architectures may have their own terms.

Catalogue entries from upstream documentation (not downloaded):
- PureScale 2.0: SAFMN 2×, sharper 2×, 4×; PyTorch and advertised ONNX variants; requires modified safmn.py in certain hosts.
- PureScale 1.0: RealPLKSR 2×, with FP16 ONNX advertised.
- PureVision 1.0: ESRGAN-based restoration 1× and upscale 2× (upstream README references daredevilstudio release URLs; verify availability and ownership independently).
- Upstream describes chaiNNer interoperability. No generic ONNX availability is guaranteed for every checkpoint.

Integration policy: register metadata and model IDs only, DISABLED and non-commercial licence-required. No automatic model fetch; no bundled weights or source; no executable pipeline; no implied NPU compatibility. Preserve original MTB LSR native upscaling and previously registered V2UP provider. A separately licensed model can be imported through the new shared UpscaleRegistry capability interface, with explicit licence approval, verified device support, provenance and quality comparison. Avoid guessing output rights for generated media; assess exact model and use licence before authorizing commercial workflows.

Status: registry metadata and tests planned; production model inference NOT connected.