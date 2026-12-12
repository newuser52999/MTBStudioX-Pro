# MTBStudioX Pro — WindowsNext

MTBStudioX Pro is the creative application. Hybrid Engine is the shared main runtime; the selectable specialist engines are Fighting, Platformer/Metroidvania, Survival Horror, and SIM MAKE.

## Windows build profiles

Run these from a Visual Studio 2022 Developer PowerShell or a shell with CMake and the Windows SDK available:

### Fast application build (default)
```powershell
cmake --preset fast-windows
cmake --build --preset fast-windows
```
Builds the application without compiling test executables.

### Smoke verification (12 tests)
```powershell
cmake --preset smoke-windows
cmake --build --preset smoke-windows
ctest --preset smoke-windows
```

### Full regression verification
```powershell
cmake --preset full-windows
cmake --build --preset full-windows
ctest --preset full-windows
```

The full regression profile is opt-in. All test source files remain in the repository; the fast profile does not compile them.

## Optional providers

SDL3 controller support, DXCore NPU detection, and libVLC media playback are opt-in integrations. The core application should not require these packages when their options are OFF. Audio, image, video, 3D, animation and game-development capabilities remain product priorities.

## Current integration status

The Windows CI fast application build has passed on the latest build-profile commits. The Hybrid Engine integration branch is being repaired and must pass its Windows Release build and regression tests before it is merged. A successful compile does not by itself establish that every studio/editor or provider is complete.

© 2026 MTBSTUDIOX.
