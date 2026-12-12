# NPU research index (optional)

Source topic: https://github.com/topics/npu?o=desc&s=
Reviewed: 2026-12-12.
This is a *live discovery page* of unrelated repositories, not a repository/library/SDK. Do not copy or automatically install items from this index.

Potential relevant projects currently visible include:
- https://github.com/lemonade-sdk/lemonade — local LLM serving optimized for GPUs/NPUs.
- https://github.com/ROCm/FastFlowLM — AMD Ryzen AI NPU/iGPU LLM inference runtime.
- https://github.com/microsoft/ai-dev-gallery — Windows local inference examples.

MTBStudioX Pro requirements:
- Hardware capability detection, explicit user choice, NPU -> supported GPU -> CPU fallback with device/provider transparency.
- Treat LLM inference and image upscaling as DIFFERENT workloads; no assumption an LLM runtime can run an image super-resolution model.
- Offline/local-first operation once models are locally installed; never silently pull model binaries or send media externally.
- Per-repository licence/security/dependency review before adding code; default disabled, no mandatory Windows build changes.

Status: topic reference saved only; no engines imported or connected to production runtime.
