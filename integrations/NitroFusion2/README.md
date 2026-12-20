# Optional NitroFusion2 schedule adapter

Copyright 2026 MTBSTUDIOX — MTBSTUDIOX PRO.

A minimal C++20 port of the scheduling data from [NitroFusion2 inference.py](https://github.com/ChenDarYen/NitroFusion2/blob/c3f6979e7e595ccd1e8c8bde7e546be0df1a575e/inference.py), blob `1cab3f6546f78c8171927822394f8eefab988f2e`. Copyright 2026 The NitroFusion2 Authors. Adapted header under Apache-2.0; full upstream license included as LICENSE. No upstream Python runtime, model weights or custom nodes vendored.

Use `mtb::nitrofusion2::make_schedule(count, adapter_available)` solely when a separately validated local NitroFusion2 provider supports the requested count. Apply scheduler shift once in the backend. Pass only the first step_count raw sigmas; set the corresponding LoRA scale *before* each step (explicitly reset the adapter at completion/failure); Diffusers guidance_scale=0 is not ComfyUI CFG=1. The backend must own pipeline state and isolate concurrent jobs. One/two steps are the upstream primary workflows; 3/4 are exposed by inference.py, not independently quality-verified here.

The existing HybridAI provider selector remains the authority. No new runtime, model download, online service, CUDA dependency, project serialization or standalone-game changes. CPU/GPU fallback is a responsibility of the existing provider routing, not simulated by this schedule. Until a real backend passes model/weight provenance, shared UMA admission, AMD gfx1150 memory/latency trials and CPU fallback verification, leave this optional provider disabled. GGUF sizes are model file sizes, not peak UMA use; Qwen encoder, VAE, latent buffers and optional LoRA also consume memory.

Claude handoff: register schedule_test.cpp as a focused C++20 test if adopting this module; leave root/AppShell/CMake/CI files to Claude. Next real integration target is the existing optional local image workflow boundary; validate actual backend output and import via existing asset pipeline. Never treat this pure schedule as an operational image generator.

Direct standalone check:
```sh
g++ -std=c++20 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror schedule_test.cpp -o schedule_test
./schedule_test
```

Source review: upstream README, inference.py, LICENSE, 1-step/2-step GGUF workflows at pinned commit; repository and model licenses reviewed separately at metadata level only for model weights. No models downloaded or executed.

Verification (21 Dec 2026 Perth): GCC 14.2 strict C++20 Release with NDEBUG, 124 checks passed. ASan/UBSan: 124 checks passed with leak detection disabled because the host LeakSanitizer fails under ptrace. No Windows, model inference, AMD hardware or complete engine build was executed. Upstream LICENSE git blob verified as c01dde9ffae8cf25ce32b986c480f4b49d7fa040.
