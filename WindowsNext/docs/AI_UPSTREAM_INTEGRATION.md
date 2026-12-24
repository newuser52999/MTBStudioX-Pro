# Local AI upstream integration candidates

Owner requirement: free commercially compatible dependencies, offline-first, optional acceleration, no mandatory paid APIs.

| Upstream | Intended use |
|---|---|
| https://github.com/ggml-org/llama.cpp | Local prompt and code inference |
| https://github.com/microsoft/onnxruntime | Shared model inference |
| https://github.com/microsoft/DirectML | Optional Windows GPU backend |
| https://github.com/hexgrad/kokoro | Local voice |
| https://github.com/xinntao/Real-ESRGAN | Image upscale |
| https://github.com/comfyanonymous/ComfyUI | Optional external image workflows |
| https://github.com/ggml-org/whisper.cpp | Local speech recognition |
| https://github.com/FastFlowLM/FastFlowLM | AMD NPU feasibility investigation |

Candidates only: verify repository availability, exact revision, code and model licenses, transitive dependencies, hardware support and redistribution obligations before adoption. Keep optional processes separate from standalone game runtimes. Reuse existing prompt provider routing and avoid duplicate inference stacks. Claude owns CMake, CI and editor integration; coordinate before adding dependencies. No upstream source downloaded or compiled by this documentation change.
