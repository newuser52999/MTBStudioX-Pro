# MTBStudioX Pro shared upscaler registry

Independent C++17 capability and licence gate for MTB LSR, V2UP and external image-restoration/upscaling models. This layer is selection only, NOT inference or actual video upscaling. External backends are disabled by default; no remote model downloads.

The `limitlesslab/AI-upscaling-models` metadata is restricted by CC BY-NC-SA 4.0. Commercial processing is denied unless an independent commercial licence is obtained, verified, and model metadata is updated. Merely setting the request flag cannot override the model's noncommercial licence. Individual architecture/code and weight licensing may differ; do not copy checkpoints without review.

The catalogue records *potential scale factors*, not verified hardware acceleration. NPU remains unavailable until an NPU backend is actually proven. V2UP Real-ESRGAN is a separately licensed optional provider, not automatically proof that its model weights can be redistributed.

To build: `cmake -S . -B build && cmake --build build && ctest --test-dir build --output-on-failure`

For full application wiring, connect to the Video Studio/AssetDatabase and MTBL SR selection controls using actual AppShell project tree. Implement job/process I/O, sandboxed model import, previews, performance regression checks and real AMD Windows tests separately.

## RelayVSR candidate (2026-12-21)
- Source: [RelayVSR streaming implementation](https://github.com/kopperx/RelayVSR/blob/a9c72a88f4c68c3df31f315ea8972feba640e3d0/refvsr_inference/runtime/streaming.py) (Apache-2.0; blob 349dc00585de073f379e29b8f1e3d804ab90b47f). The adapted C++ cursor retains one shared endpoint, suppresses duplicate frame output and handles short final windows with constant scheduling storage. Preserve the original frame timestamps and audio at the media host; the cursor does not decode, allocate frames or rewrite project files.
- [stable-diffusion.cpp RelayVSR documentation](https://github.com/leejet/stable-diffusion.cpp/blob/f5917dd27b6297f65683d1d8aaabf1990dc21e60/docs/models/relay_vsr.md) (MIT) identifies a DGL-only 2x/4x implementation. Its example loads the clip into memory (256 MiB input limit) and uses a CUDA-named RNG; do not use it wholesale or infer Vulkan/CPU support. Check actual RNG/backend compatibility and use a bounded local worker.
- [Comfy-Org RelayVSR checkpoint card](https://huggingface.co/Comfy-Org/RelayVSR) declares Apache-2.0; verify exact revision, component hashes, upstream model terms and notices before installing/redistributing. Select matching scale-specific DiT and Flash VAE; ordinary Wan VAE is incompatible. Neither model pair nor a worker is bundled. Catalogue records use Unknown licence and no supported devices until verification; they are default OFF.
- Handoff: use existing shared UMA admission before allocating each window or model; native MTB LSR CPU resampling remains the non-AI fallback, not a RelayVSR inference claim. Keep the existing timeline, original audio, colour and project v9 authority. No CUDA, paid service, downloads, UI, CMake, CI or serialized IDs added.
- `TemporalWindowCursor` is an offline known-frame-count planner (1..UINT64_MAX; window 2..16). Decode each window including the shared endpoint, emit starting at `skip_output`. No inference, cache tensor ownership, device execution or worker implemented in this patch.
