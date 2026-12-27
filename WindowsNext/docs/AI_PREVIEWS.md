# AI previews in the Windows build

Extract the entire x64 editor package. Launch MTBStudioX Editor.exe for the Qt editor or MTBStudioX Pro.exe for the native shell. Both offer **AI previews** in the menu bar. Selecting a new scene replaces the previous preview. These are dedicated playable scenes and leave your project untouched.

- Mountain dojo uses the combat policy, guard-break rules and adaptive sparring. Choose 1 to 4 for Easy, Normal, Hard or Extra Hard. Use the arrows to move, X to guard and K for a palm strike. F2 toggles local player habit learning. F3 asks before clearing the selected difficulty.
- Alpine sprint includes trained opponents, passing and collisions. C changes the camera and A toggles assistance.
- Survival and the tactical map use NPC navigation. Ruins and SIM MAKE demonstrate platforming and city scenes. Jump training runs the live jump agent.

In the dojo and 3D game previews, P starts or pauses, R resets, F11 toggles fullscreen and Esc closes. In supported scenes use Q for quality, T for the ray-tracing option, L for a paused path-traced photo, and M for a high-resolution export. Performance depends on the GPU and driver. Photo rendering and 12K export are offline operations.

The trained policies and scene resources are embedded. Optional local overrides and sparring habits use %LOCALAPPDATA%\MTBStudioX\WindowsNext\AI\Training. Avoid running simultaneous learning sessions against the same profile. Player habits are separate from build lessons.

Configure WindowsNext with MTB_BUILD_QT_EDITOR=ON and build mtbstudiox_editor to build both applications. For regressions also enable BUILD_TESTING and MTB_FULL_TEST_SUITE and build all targets before CTest.
