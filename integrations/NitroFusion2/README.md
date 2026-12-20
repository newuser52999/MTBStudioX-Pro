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

## Follow-up: local image job preflight (21 Dec 2026 Perth)

`local_preflight.hpp` combines the already-existing schedule and HybridAI selector with the read-only API of the authoritative `MtbUmaMemoryManager` (exact blob `f28f611824b2c9a4b584f8e5866475eda0123002` from `claude-integration/graphics-reconcile-20261219` commit `222f1417d3f96eb9b3ab9132f20471efd2e58f85`). It accepts only an exact request-matched, caller-verified model bundle/profile. Profile memory must be a conservative incremental simultaneous CPU/GPU upper bound, including weights, encoder, VAE, activations, staging and CPU image output; on-disk sizes are NOT peak memory. The profile must be invalidated on model, quantization, backend, settings or device changes. CPU profiles must not require GPU memory. Unknown/estimated OS memory and missing live GPU allowance do not authorize GPU work. CPU fallback requires its own verified and admissible profile. No NPU/online/paid providers are offered.

Result is a read-only proposal, not a reservation or entitlement: under the existing ledger owner serialization revalidate capabilities and live memory, reserve via the approved lifetime-token/shared UMA owner, allocate, and release only after real completion. No automatic eviction, duplicate accounting, model loading, or job dispatch. Memory competition between check and admission requires revalidation; refusal/unavailable is preferable to overcommit. Externally-owned worker memory must be accounted coherently by the shared owner before enabling. No physical backend is available or certified here.

The test intentionally uses the **real** reconciled UMA header. That header is absent on this PR's physics base; do not copy it into this PR, build an imitation, or register this follow-up test until the authoritative UMA reconciliation lands. The earlier schedule test remains standalone. On a tree containing both changes, from repo root:
```sh
g++ -std=c++20 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -I WindowsNext/Source/Core integrations/NitroFusion2/local_preflight_uma_test.cpp -o local_preflight_test
./local_preflight_test
```
Verified in isolated scratch against actual reconciled UMA header and test (both git blobs matched): GCC 14.2 strict C++20 Release: 110 preflight, 124 schedule, 105 existing UMA checks PASS. ASan/UBSan: 110 new checks PASS (LSan disabled, host restriction). Fixture snapshots are synthetic 32 GiB scenarios, not device probes. Windows, actual image quality, model compatibility, peak bound measurement, AMD hardware inference and complete app integration remain unverified.

Potential future local backend: leejet/stable-diffusion.cpp Z-Image documentation supports a GGUF DiT and Qwen encoder plus matching VAE; this does NOT establish NitroFusion2 schedule or per-step LoRA compatibility. Verify exact pinned backend, licenses, actual one-step generation, CPU and AMD Vulkan/HIP measurements before adopting. No additional upstream code or model imported in this follow-up.

## Follow-up: explicit backend schedule and optional C API adapter (21 Dec 2026 Perth)

Pinned backend research: [leejet/stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp/tree/f5917dd27b6297f65683d1d8aaabf1990dc21e60) (MIT repository license, redistribution/transitive review still required). Exact public header `include/stable-diffusion.h` blob `b4ae5ea4201ed3af8cd156c6d659c280ca73484c` was recovered and git-hash checked locally; it is NOT vendored. Reviewed `src/api/options.cpp` (blob `fa555d27f7578084316ade0717888cd07e07dac2`), `src/api/templates/image.dgl` (blob `06b50c4fc815c829379a4a2c64018cea964bbdee`), DGL sampling, predictor switching, Z-Image model integration, CMake CPU/Vulkan/HIP switches and options docs. The explicit array is consumed directly, without make_sigmas; it requires decreasing nonnegative sigmas ending in zero. Stable-diffusion.cpp's positive-only CFG convention is 1; Diffusers Z-Image's is 0. No assumption that RNGs, model weights, internal predictions, image quality or hardware results are identical.

Static flow-match formula checked against [Diffusers scheduler](https://github.com/huggingface/diffusers/blob/0a0bdb377aa7716a1f5033faaa370c088f6903a8/src/diffusers/schedulers/scheduling_flow_match_euler_discrete.py) blob `c0c64198be50da002fd0c7032991428907f3e59c` and [Z-Image-Turbo base scheduler configuration](https://huggingface.co/Tongyi-MAI/Z-Image-Turbo/blob/8baca7fb567bd13703049f88c470abeb00b8fba0/scheduler/scheduler_config.json) (fixed shift, no dynamic shift). Only the canonical NitroFusion2 plan is accepted; compute the shifted F32 table and one terminal zero. The adapter does not reapply the shift. The endpoint is not an additional denoising evaluation. Mathematical fixtures check fractions for 1–4 steps to a float tolerance, not cross-engine bit parity.

`sd_schedule_options.hpp` creates a fresh ordinary C API image options handle, applies the explicit schedule, logical step count, Euler method, positive-only CFG and disabled cache, and transfers ownership only after all setters succeed. It **refuses** any plan with a nonzero per-step LoRA scale: the ordinary C API has static LoRA options and cannot express the NitroFusion2 variable weights. No-LoRA 2–4-step schedules are accepted structurally, not quality certified. A 1-step canonical plan with zero scale does not attach the adapter. DGL documents explicit sigma vectors and logical-step `switch_predictor` with derived LoRA models; that multi-variant execution still needs real model/peak-memory testing and is not implemented or enabled here. Do not invoke ordinary generation with a variable-LoRA plan or add any other conditioning to these fresh options.

The C API adapter is an optional header consumed only by a vetted backend owner. No real backend library was linked; the API-contract test links intentional test doubles against the exact public header only. It checks correct option keys/order and ownership, early unsupported-path refusal, create failure and all five setter failures. Do not link test doubles into shipping software or a real model smoke test. No third-party runtime, binary, dependency tree or weight files are imported by this change.

From repo root, with the pinned unmodified public header externally available:
```sh
g++ -std=c++20 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror integrations/NitroFusion2/explicit_sigma_schedule_test.cpp -o explicit_sigma_schedule_test
./explicit_sigma_schedule_test
g++ -std=c++20 -O2 -DNDEBUG -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -I /path/to/pinned/include integrations/NitroFusion2/sd_schedule_options_test.cpp -o sd_schedule_options_test
./sd_schedule_options_test
```

Actual GCC 14.2 strict Release: 132 explicit sigma checks PASS, 159 API-contract checks PASS (test double only), earlier 124 schedule checks rerun PASS. ASan/UBSan: 132 + 159 checks PASS (LSan disabled due host restriction). Full backend build, real C API call/ABI linkage, DGL, image quality, hardware/UMA measurement and Windows runtime remain unverified. No model downloaded or executed; the execution gate remains disabled. Claude: prefer real 1-step local smoke after backend/license/UMA reconciliation; do not register backend-dependent tests until the pinned header is available and isolated from shipping targets.
