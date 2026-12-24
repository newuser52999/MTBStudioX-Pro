# MTBStudioX Pro module build

Run from the repository root with CMake 3.21 or newer and C++20.

```sh
cmake -S packages -B out/modules -DCMAKE_BUILD_TYPE=Release
cmake --build out/modules --config Release --parallel 2
ctest --test-dir out/modules -C Release --output-on-failure
```

For the combined x64 Windows build, use Visual Studio 2022 with Desktop development with C++ and the Windows SDK installed.

```powershell
cmake -S packages -B out/pro -G "Visual Studio 17 2022" -A x64 -DMTB_INCLUDE_WINDOWS_PRO=ON -DBUILD_TESTING=ON -DMTB_FULL_TEST_SUITE=ON
cmake --build out/pro --config Release --parallel 2
ctest --test-dir out/pro -C Release --output-on-failure
```

The combined configuration builds WindowsNext with the grounded rig preview and the module regression tests. The expected application path is `out/pro/WindowsNext/Release/MTBStudioX Pro.exe`. Native Windows and hardware checks are still required. See [hardware checks](../WindowsNext/docs/HARDWARE_CHECKS.md).

## Integration scope

* Link the `mtb_grounded_character` target and include `grounded_character.hpp`. Pass a generated humanoid's local rotation frame, root motion in terrain coordinates and foot settings to `mtb::characters::grounded_character_pose`. It plants both feet, preserves the animated ankle orientations and returns local bones for the project session. An unreachable, steep or out-of-bounds contact leaves the previous skeleton intact. This is a planted pose, with no walking cycle or pelvis compensation.
* [The integration test](tests/grounded_character_test.cpp) shows character registration, pose updates, project persistence and reconstruction of both feet. The DX12 character preview also samples the active sprite clock through the same pose solver.
* Hybrid AI review links discovery, persisted evidence and retrieval. The test reopens the repository and checks the next review. Eligibility still requires human approval.
* Stage publication uses the shared registry. Tests exercise Game, Asset3D, Animation, Movie and Simulation permissions and memory budgets. Studio UI workflows remain unverified.
* The aggregate build selects patch 29 for telemetry because patch 18 defines the same target. Standalone package builds remain available.

## Inspecting the rig

In the combined build, import a sprite sheet, set the grid and enable **Character preview**. Hold **F8** while the DX12 preview is active. A teal skeleton on the right bends its knees over a reference slope. Pause, seek or change the playback speed to inspect contact. Release F8 to hide the skeleton. Fighting mode uses its own renderer.

The sheet supplies timing and facing. The diagnostic uses a generated humanoid and a fixed incline. It does not infer motion from image pixels or modify the saved character. The project integration test supplies real joint rotations and a generated stage separately.

## MinGW x64

Use the same package entry point with a Windows x64 MinGW toolchain and a single-configuration generator. Set `CMAKE_BUILD_TYPE=Release`, `CMAKE_EXE_LINKER_FLAGS=-static`, `MTB_INCLUDE_WINDOWS_PRO=ON` and `MTB_RESIZE_CSO` to the absolute path of the compiled shader. Build target `mtbstudiox_pro`. To compile the shader with the Windows SDK, run the following from the repository root.

```powershell
fxc.exe /nologo /T cs_5_1 /E main /Fo resize_rgba.cso WindowsNext/Source/Shaders/resize_rgba.hlsl
```

Keep the shader next to the executable. The MinGW build imports Media Foundation at launch, so Windows N editions require the Media Feature Pack. The MSVC build retains the repository's delay-loading configuration.
