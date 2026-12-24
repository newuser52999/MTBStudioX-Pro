# Cinema browser renderer check

Run this test in a WebGL 2 browser on the computer you want to check. It uses the native Cinema scene generator, 52 bone transforms, shot cameras, shadow projection and the shared GLSL shader. It requests the high-performance adapter. Browser settings and the graphics driver determine the renderer that actually runs.

The full test renders 216 frames each at 1920 × 1080, 2560 × 1440 and 3840 × 2160. The 7680 × 4320 test renders 24 frames. **Quick test** samples one frame per shot. The test allocates one full-resolution, single-sample color and depth target at a time and checks the downscaled preview for blank or repeated frames. Elapsed time includes browser scheduling and readback. The graphics label comes from the renderer string and is not hardware attestation.

Use [Cinema Setup](../CinemaSetup/README.md) for native Windows OpenGL, hardware video encoding, H.264 decoding and editor timeline tests.

## Build locally

Use CMake 3.20+, a C++20 compiler and Qt 6.4+ with Qt Gui. Ensure the Qt runtime is on the loader path when generating the scene. From the repository root run

```sh
cmake -S tools/CinemaWebCheck -B build-browser -DCMAKE_PREFIX_PATH=/path/to/Qt
cmake --build build-browser --config Release --target web
python -m http.server --bind 127.0.0.1 --directory build-browser/web 8080
```

Open http://127.0.0.1:8080 and select **Render only**. The static build runs locally. **Save browser report** downloads a JSON summary. The sharing control is hidden in the static build. A private host may explicitly enable it with a same-origin report receiver. It only sends test metadata when enabled and checked.

Run the optional browser regression check with Python Playwright and Chromium installed. Pass a system Chromium executable as the second argument if needed.

```sh
python tools/CinemaWebCheck/test_browser.py build-browser/web
```

## Verify browser MP4 exports

Add `-DCINEMA_WEB_MP4=ON` to the CMake configure command and rebuild the web target. This downloads a checksum-pinned [Mediabunny 1.66.8](https://www.npmjs.com/package/mediabunny/v/1.66.8) archive at build time. The site serves the browser bundle and its MPL 2.0 license locally. The default graphics-only build works offline.

Open the site on localhost or HTTPS in a WebCodecs-capable browser. Select **Render and verify MP4s** and keep the tab visible. Save the files before starting another test. The browser writes silent 24 fps video from the full-size WebGL canvas. Each MP4 is demultiplexed and decoded locally. Verification checks the codec, dimensions, frame timestamps, duration, decoded count and a downsampled image of every decoded frame for blank or repeated pictures.

The test requests hardware encoding in order of H.264, AV1, HEVC and VP9 support at each size. If unavailable or the encode fails verification, it can retry with a software preference for H.264 or VP9. VP9 allows 8K MP4 output on browsers with a lower H.264 limit. WebCodecs exposes a preference, so the results cannot establish the actual hardware encoder. For AMD AMF, NVIDIA NVENC or Intel Quick Sync verification use the Windows test above.

Run the browser MP4 regression check with FFmpeg and ffprobe on PATH. It independently checks every downloaded MP4 and covers cancellation and unavailable WebCodecs. Add `--full` to run all 672 frames.

```sh
python tools/CinemaWebCheck/test_browser.py build-browser/web --mp4
```

## Regenerate the Stage Studio art

The Qt play test uses a pre-rendered 7 × 3 RGBA sheet so that drawing the explorer does not require a live GL context. Cell zero is idle. The other cells are one 20-frame running cycle. The jump uses the two flight poses from that cycle. The landscape is a separate camera pass with the actor and its shadow disabled.

Build the exporter in `build-browser` as above. Use Python 3.9+ with Playwright and Chromium. The script uses Chromium on PATH or the Chromium installed by Playwright. For the open-face sheet, put Qt 6's `rcc` on PATH. Run these commands from the repository root.

```sh
python tools/CinemaWebCheck/bake_stage.py
python tools/CinemaWebCheck/bake_stage.py --portrait
```

Both commands check the rendered cells for clipping and empty frames. Their default destination is `build-browser/stage-preview`. Append `--write` to replace the corresponding art under `WindowsNext/Source/Editor/resources`. The first command creates ember.png and basin.jpg. The second builds a temporary Qt resource bundle from the local mesh and creates ember-face.png.

The open-face model and images use an adapted CC BY 3.0 head scan. See the [editor credit](../../WindowsNext/Source/Editor/THIRD_PARTY_NOTICES.txt) for attribution when publishing.
