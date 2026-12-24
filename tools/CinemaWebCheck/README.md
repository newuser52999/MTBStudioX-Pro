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

Open http://127.0.0.1:8080 and select **Run 1080p through 8K**. The static build runs locally. **Save browser report** downloads a JSON summary. The sharing control is hidden in the static build. A private host may explicitly enable it with a same-origin report receiver. It only sends test metadata when enabled and checked.

Run the optional browser regression check with Python Playwright and Chromium installed. Pass a system Chromium executable as the second argument if needed.

```sh
python tools/CinemaWebCheck/test_browser.py build-browser/web
```
