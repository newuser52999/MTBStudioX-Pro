# Character cinema

For the integrated C++ version see [Windows editor instructions](../../WindowsNext/docs/CHARACTER_CINEMA.md). The following instructions cover the standalone Python companion.

Create an animated explorer, scrub a shot sequence and export a silent film for the MTBStudioX timeline. The companion uses the repository's C++20 humanoid rig and locomotion solver on a flat set. The GLB and film share a fitted pressure suit, skin and animation keys. The GPU renders a procedural desert, visor reflections and projected shadows. The setup is independent of Wan, CUDA and model downloads.

## Windows setup

Keep the directory layout intact, including the sibling packages directory at the repository root. Install 64-bit Python 3.11 with Tk and the py launcher, CMake 3.20 or later, Visual Studio 2022 Desktop development with C++, and FFmpeg with ffprobe and libx264 on PATH. Preview and film export need an OpenGL 3.3 driver.

1. Open **x64 Native Tools Command Prompt for VS 2022** in `integrations\VideoGeneration`.
2. Run `SetupCinema.cmd`. It creates a separate environment in LocalAppData and compiles the motion bridge under `build-motion`.
3. Launch `Cinema.cmd`. Open an existing `generation.json` or edit the controls. Scrub the slider to inspect a pose or cut.
4. Select **Export animated GLB** for just the model and recipe, or **Export film + GLB** for both plus the verified MP4. Each export uses a new folder.
5. In a saved WindowsNext project, choose **Timeline preview → Import MP4** and select `preview.mp4`. The editor imports a copy. Save the project again. The editor mesh viewport reads static triangles. Use an animation-capable glTF viewer for the GLB motion.

## Linux setup and command line

Use Python 3.11 or newer, a C++20 compiler, CMake, FFmpeg with libx264, ffprobe and OpenGL 3.3 through EGL. Tk and an X display are needed only for the GUI. Run from `integrations/VideoGeneration`.

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements-cinema.txt
python build_motion.py
python studio.py
```

For headless use, replace the last command with one of these. The output directory must exist.

```sh
python direct.py --quality full
python direct.py --name Tide --palette lagoon --gait run --speed 1.1 --shots track:48,portrait:36,reveal:84
python direct.py --character-only --height 1.7 --build 1.05 --legs 0.49 --palette polar
python direct.py --project /path/to/generation.json --quality draft --output .
python -B -m unittest -v test_cinema test_generate
```

| Control | Supported settings |
| --- | --- |
| Body | Height parameter 1.4–2.2 m, build multiplier 0.85–1.20, leg ratio 0.46–0.54. The helmet extends above the rig. |
| Appearance | ember, polar, lagoon |
| Motion | idle, walk, run or journey, speed 0.5–1.5×. Journey blends idle → walk → run → walk → idle over 7.1 seconds at 1×. |
| Shots | wide, portrait, track, reveal. Use `move:frames` separated by commas, 2 or more frames per shot. |
| Duration | 24 fps, up to 720 frames and 32 shots |
| Resolution | draft 640×360, hd 1280×720, full 1920×1080 |

The camera interpolates azimuth, distance, eye height, aim and field of view with a quintic curve. Cuts reset the camera clock and preserve absolute actor time. The last animation key sits one frame period beyond the last displayed frame so the GLB and MP4 durations agree. The suit uses rigid joint attachments, including mitten-style gloves. It does not simulate fabric or individual finger movement. Lighting effects belong to the renderer. The GLB carries geometry, vertex colors, skin and animation.

The film exporter streams RGB frames into FFmpeg and checks H.264, yuv420p, dimensions, rate, decoded count and the editor's 128 MiB import limit. It stages the files together before exposing a completed take. The recipe stores frame ranges and output digests. Reopening a recipe regenerates the model and shots. Encoded bytes can differ between graphics drivers and FFmpeg versions.

## Implementation references

- [Khronos glTF 2.0](https://registry.khronos.org/glTF/specs/2.0/glTF-2.0.html) for skin matrices, animation channels and GLB layout
- [ModernGL context reference](https://moderngl.readthedocs.io/en/stable/reference/context.html) for standalone framebuffers and rendering
- [FFmpeg formats](https://ffmpeg.org/ffmpeg-formats.html#rawvideo) for raw RGB input and MP4 fast start
