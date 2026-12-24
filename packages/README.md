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

The combined configuration adds the existing WindowsNext project alongside the modules. The expected application path is `out/pro/WindowsNext/Release/MTBStudioX Pro.exe`. The Windows build, application startup and hardware checks remain unverified. See [hardware checks](../WindowsNext/docs/HARDWARE_CHECKS.md).

## Integration scope

* Link the `mtb_grounded_character` target and include `grounded_character.hpp`. Pass a generated humanoid's local rotation frame, root motion in terrain coordinates and foot settings to `mtb::characters::grounded_character_pose`. It plants both feet, preserves the animated ankle orientations and returns local bones for the project session. An unreachable, steep or out-of-bounds contact leaves the previous skeleton intact. This is a planted pose, with no walking cycle or pelvis compensation.
* [The integration test](tests/grounded_character_test.cpp) shows character registration, pose updates, project persistence and reconstruction of both feet. AppShell still needs a playback call site.
* Hybrid AI review links discovery, persisted evidence and retrieval. The test reopens the repository and checks the next review. Eligibility still requires human approval.
* Stage publication uses the shared registry. Tests exercise Game, Asset3D, Animation, Movie and Simulation permissions and memory budgets. Studio UI workflows remain unverified.
* The aggregate build selects patch 29 for telemetry because patch 18 defines the same target. Standalone package builds remain available.
