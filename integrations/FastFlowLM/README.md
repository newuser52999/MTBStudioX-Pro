# FastFlowLM — optional AMD local AI inference provider

Upstream: https://github.com/ROCm/FastFlowLM
Reviewed: 2026-12-12. Branch: main.

FastFlowLM is an AMD Ryzen AI runtime for LLM and supported multimodal inference. It supports XDNA2 NPU devices, with a documented hip-ep iGPU route on Windows and Linux. It is NOT automatically a generic NPU super-resolution/upscaler engine.

## Candidate integration
- User-selectable **Local AI / Prompt Workspace** backend, default OFF.
- Potential server bridge via the upstream's REST/OpenAI-compatible interface (verify live endpoint and model list before sending data). Default server port documented as **52625**; start explicitly with `flm serve llama3.2:1b` or chosen model.
- Distinguish selected inference device (NPU or iGPU) from fallback policy; CPU fallback needs a different compatible backend when FLM cannot run a model.
- No auto-install, no model auto-download or network requests from MTBStudioX Pro.

## Compatibility
Upstream claims XDNA2 Ryzen AI support (Strix, Strix Halo, Kraken, Gorgon Point), with NPU driver **32.0.203.311 or later** per current README. Detect actual hardware and driver first. Do not infer that any AMD GPU or non-XDNA2 CPU can execute FLM NPU kernels. Windows 11 AMD device tests have not been performed.

## Licences
- Runtime orchestration/CLI: MIT, https://github.com/ROCm/FastFlowLM/blob/main/LICENSE_RUNTIME.txt (copyright AMD 2026).
- Prebuilt NPU kernel/engine binaries: **separate** FastFlowLM NPU Binary License, https://github.com/ROCm/FastFlowLM/blob/main/LICENSE_BINARY.txt, redistribution unmodified only with licence bundled.
- Developer kit source may include per-file licence exceptions. See THIRD_PARTY_NOTICES.txt and check model weights separately.
- Upstream asks to attribute: Powered by [FastFlowLM](https://github.com/ROCm/FastFlowLM).

## Next tasks
1. Hardware and NPU driver probe, without assuming compatibility.
2. Optional local-server readiness and model list test through documented server schema.
3. Build opt-in request/response adapter with timeouts, explicit prompt/asset approval and no automatic downloads.
4. Test with mocked service, then with actual compatible Windows Ryzen AI hardware.

Status: source reference registered. No FLM binary, model weights or source vendored. No full app wiring or hardware test.
