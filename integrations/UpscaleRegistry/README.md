# MTBStudioX Pro shared upscaler registry

Independent C++17 capability and licence gate for MTB LSR, V2UP and external image-restoration/upscaling models. This layer is selection only, NOT inference or actual video upscaling. External backends are disabled by default; no remote model downloads.

The `limitlesslab/AI-upscaling-models` metadata is restricted by CC BY-NC-SA 4.0. Commercial processing is denied unless an independent commercial licence is obtained, verified, and model metadata is updated. Merely setting the request flag cannot override the model's noncommercial licence. Individual architecture/code and weight licensing may differ; do not copy checkpoints without review.

The catalogue records *potential scale factors*, not verified hardware acceleration. NPU remains unavailable until an NPU backend is actually proven. V2UP Real-ESRGAN is a separately licensed optional provider, not automatically proof that its model weights can be redistributed.

To build: `cmake -S . -B build && cmake --build build && ctest --test-dir build --output-on-failure`

For full application wiring, connect to the Video Studio/AssetDatabase and MTBL SR selection controls using actual AppShell project tree. Implement job/process I/O, sandboxed model import, previews, performance regression checks and real AMD Windows tests separately.
