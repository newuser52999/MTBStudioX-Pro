# V2UP optional video processing provider — MTBStudioX Pro

Upstream: https://github.com/mikecastrodemaria/v2up-video-upscaler-pro
Source reviewed 2026-12-12. Apache License 2.0; upstream LICENSE copyright 2025 Video Upscaler Pro Contributors. Separate model checkpoints (Real-ESRGAN, SwinIR, BasicVSR++, RIFE) and dependencies require their own license checks.

## Hybrid placement
- Optional Video Studio offline worker, independent from MTB LSR. Never replace MTB LSR's native rendering, resampling, color pipeline, or user-configured export settings.
- Capabilities per upstream README: Real-ESRGAN spatial 2×/4×/8×, SwinIR spatial, BasicVSR++ temporal 4×, RIFE interpolation; reverse video, frame export; preview and H.264/H.265 export paths.
- Treat 2×/4×/8× as workflow offerings, not universal guarantees for each model. Check chosen model's actual supported scales before job submission. The README itself has some inconsistent ‘working’/‘coming soon’ descriptions for RIFE: test live functionality.
- Preserve custom 720p/1080p/1440p/4K/8K/10K/12K targets via a separate MTB LSR post-scale step only if resources allow and input, hardware and codec limitations permit. Never imply that 12K is an upstream V2UP model's native scale.
- Upstream provides CLI for reverse/export, a Gradio UI on localhost:7860, and Python functions for processing. It does not document a stable REST API for upscale jobs: do not assume one exists or use Gradio internals as a stable API.
- No auto-install, auto-download of weights, or background network access. Default OFF, local-only; bounded workers, staged paths, progress/cancel, resource/memory/time limits, preview-before-apply, AssetDatabase import with immutable originals and undo.
- Hardware: Python 3.10–3.12 is explicitly recommended, GPU path targets NVIDIA CUDA; Windows AMD GPUs are **not** validated by this repository's default install script. CPU fallback may be slow. No proven XDNA NPU support.

## Deliverables
Independent C++17 model/operation chooser in `provider/` plus local mock tests. This is selection and validation logic, **not** a full V2UP runtime wrapper. The V2UP repo is reference-only; no source, weights or installers imported. Main Windows AppShell wiring, real model inference and exported media tests pending.
