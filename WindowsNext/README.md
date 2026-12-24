# MTBStudioX Pro — WindowsNext

MTBStudioX Pro is the creative application. Hybrid Engine is the shared main runtime; the four selectable specialist engines are Fighting, Platformer/Metroidvania, Survival Horror, and SIM MAKE.

## Local AI

Open **Local AI**, select **Start llama.cpp**, choose a GGUF and press **Start**. Keep **Connect on startup** checked to launch the server with the editor. Install the server and DLLs under `LocalAI` beside the executable. You can also connect to an existing local server. See [AI v2 setup, evidence files and native Windows verification](docs/AI_KNOWLEDGE_LEARNING_V2.md).

Once connected, select **Auto-learn** to save failure observations and test CPU image filters. For public references, choose **Connectivity → Online optional** and enable **Web sources** in Local AI. Select **Apply verified** to use passing filters in Resize image and the Direct3D image preview. **Results** shows local measurements and source status. Read the [scope and rollback instructions](docs/AI_KNOWLEDGE_LEARNING_V2.md#apply-verified-image-filters).

## Windows build profiles

Run from Visual Studio 2022 Developer PowerShell or a shell with CMake and the Windows SDK available.

### Fast application build
```powershell
cmake --preset fast-windows
cmake --build --preset fast-windows
```
Builds the application only; no test executables are compiled.

### Smoke verification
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

## Optional providers

SDL3 controller support, DXCore NPU detection and libVLC general-media playback are opt-in. Audio, image, video, 3D, animation and game-development capabilities remain product priorities. WAV, FLAC and Ogg Vorbis are supported by the native audio import path in this integration.

## Integration status

The Hybrid Engine branch includes shared services, project sessions and persistence, normalized controller routing, Windows WASAPI audio output, WAV/FLAC/Ogg import, event routing and specialist-engine runtime hooks. The Hybrid Engine integration was merged into `main` after a Windows x64 Release build and all 120 regression tests passed on the integration branch. The 13-test smoke profile passed on the merged main branch. The current 15-test smoke profile adds parallax-rig and shared asset-import pipeline verification and is being checked separately. A successful compile does not by itself establish that every studio/editor or provider is complete.

© 2026 MTBSTUDIOX.
