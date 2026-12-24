# MTBStudioX Pro — WindowsNext

MTBStudioX Pro is the creative application. Hybrid Engine is the shared main runtime; the four selectable specialist engines are Fighting, Platformer/Metroidvania, Survival Horror, and SIM MAKE.

## Windows build profiles

Run from Visual Studio 2022 Developer PowerShell or a shell with CMake and the Windows SDK available.

### Fast application build
```powershell
cmake --preset fast-windows
cmake --build --preset fast-windows
```
Builds the application only; no test executables are compiled.

### Smoke verification — 15 focused tests
```powershell
cmake --preset smoke-windows
cmake --build --preset smoke-windows
ctest --preset smoke-windows
```
Checks core services, image handling, stage background and parallax, shared asset-import pipeline, stage packaging, audio import and project persistence.

### Full regression verification
```powershell
cmake --preset full-windows
cmake --build --preset full-windows
ctest --preset full-windows
```
Builds and runs the complete regression suite. This profile is opt-in; no test source files are deleted.

## Character Studio live runtime

Open **Character Studio → Body → Height** to set a height from **1.200 to 3.200 m**.
The numeric field accepts values to the nearest millimetre (for example, 1.735 m).
Height is saved with the character and supports undo and redo.

Select **Live runtime** and click the viewport. The temporary 52-joint mannequin
uses the character's height, shoulder width and hip width. The collision capsule,
obstacles and sample tracks scale with height. The simulation leaves imported
meshes, the editable skeleton and the project scene untouched.

| Control | Action |
| --- | --- |
| W A S D, Shift | Move relative to the camera, hold Shift to run |
| Space | Jump from a supporting surface |
| F, R | Apply an impact, then recover once the ragdoll is resting |
| P, Step, Reset | Pause or resume, advance one 60 Hz tick, restart |
| Drag, mouse wheel | Orbit and zoom |
| Physics, Skeleton | Inspect collision geometry, contacts and motion, or show the bones |

**Live controls** starts on a moving platform. Choose **Rolling hills**, **Uphill 16%**
or **Flat track** for looping idle, walk, run, jump and landing playback. **Ledge climb**
shows the hand and foot contacts. Drag the timeline to pause and inspect any frame.
Playback speeds range from 0.25× to 1.5×. Switching away suspends the simulation.

### Build and verify the Qt editor

In Developer PowerShell from the repository root, use the Windows x64 Qt 6
MSVC installation with its bin directory on PATH and QT_ROOT_DIR set to its prefix.

```powershell
cmake -S WindowsNext -B build-editor -A x64 -DMTB_BUILD_QT_EDITOR=ON -DBUILD_TESTING=ON "-DCMAKE_PREFIX_PATH=$env:QT_ROOT_DIR"
cmake --build build-editor --config Release --parallel --target mtbstudiox_editor mtbstudiox_pro character_runtime_widget_test character_model_test character_model_load_edge_test character_generation_test
ctest --test-dir build-editor -C Release -R "^character_(model|model_load_edge|generation|runtime_widget)_test$" --no-tests=error --output-on-failure
```

## Optional providers

SDL3 controller support, DXCore NPU detection and libVLC general-media playback are opt-in. Audio, image, video, 3D, animation and game-development capabilities remain product priorities. WAV, FLAC and Ogg Vorbis are supported by the native audio import path in this integration.

## Integration status

The Hybrid Engine branch includes shared services, project sessions and persistence, normalized controller routing, Windows WASAPI audio output, WAV/FLAC/Ogg import, event routing and specialist-engine runtime hooks. The Hybrid Engine integration was merged into `main` after a Windows x64 Release build and all 120 regression tests passed on the integration branch. The 13-test smoke profile passed on the merged main branch. The current 15-test smoke profile adds parallax-rig and shared asset-import pipeline verification and is being checked separately. A successful compile does not by itself establish that every studio/editor or provider is complete.

© 2026 MTBSTUDIOX.
