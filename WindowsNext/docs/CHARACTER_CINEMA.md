# Character cinema in the Qt editor

1. Open a project in **MTBStudioX Editor**. In Character Studio, generate a character or edit its name, height, shoulder width and leg size. These settings fit the explorer suit to the project's character. The helmet covers the face. The procedural suit uses the 52-joint runtime rig and independent motion presets, so it does not transfer custom face, mesh, rig-tab poses or Motion Studio keys.
2. Open **Character cinema** from Character Studio or Movie Studio. Choose the suit, gait, playback rate and output size. Use Play or scrub to inspect the shot. Edit the shot list or append a shot. Each item gives the camera and number of frames, for example `wide:72,portrait:48,reveal:96`. The four moves are wide, portrait, track and reveal. Each shot lasts at least two frames. A take supports 32 shots and 720 frames at 24 fps.
3. **Add animated GLB** creates a skinned model. **Render to timeline** also creates a silent H.264 MP4 and appends individually editable shot clips after the last video clip. The character and film are under `Assets/Cinema/Take-…` in the project. The 3D model tab displays the bind pose. Open Movie Studio to play, scrub, split or move the clips. **Import MP4** adds an existing video at its detected duration.
4. Save the project to retain the settings and timeline. Undo removes the take from the catalog and timeline in one step. The files stay on disk for redo and backups. Export Package includes the registered files.

## Dependencies

The Qt editor builds the character runtime and embeds the cinema shader. No Python, model download or separate character application is required. Use Qt 6.4+ with Widgets and OpenGL, CMake 3.21+ and C++20. Preview and rendering need a desktop OpenGL 3.3 driver. For MP4 export install FFmpeg with libx264 and ffprobe on PATH before starting the editor. The editor verifies size, H.264, pixel format, frame rate, dimensions and decoded frame count before committing the take. The video size limit is 128 MiB. Windows video playback and import use Media Foundation. Windows N editions need the Media Feature Pack.

## Verification

From a Visual Studio 2022 developer shell with Qt on the CMake search path, use fresh test folders.

```powershell
cmake -S WindowsNext -B build-editor -A x64 -DMTB_BUILD_QT_EDITOR=ON -DBUILD_TESTING=OFF
cmake --build build-editor --config Release --target mtbstudiox_editor --parallel
$editor = 'build-editor/Source/Editor/Release/MTBStudioX Editor.exe'
& $editor --self-test "$PWD/editor-check" | Out-Host
& $editor --cinema-test "$PWD/cinema-check" | Out-Host
Get-Content cinema-check/cinema-test.txt
pwsh -NoProfile -File WindowsNext/tools/test_cinema_1080p.ps1 -Exe $editor -Folder "$PWD/cinema-full" -Archive "$PWD/cinema-full.zip"
```

The dedicated cinema test requires a graphics context and FFmpeg. It exercises native rendering, MP4 verification, GLB decoding, per-shot offsets, failed-import rollback, undo/redo, reopen, timeline scrubbing, MP4 import and package export. The general editor self-test does not need a GPU or FFmpeg.

The Full HD command uses the Windows desktop and your OpenGL driver. It renders a 9-second journey with cuts at 3 and 5 seconds, checks the timeline preview for decoder padding, and independently decodes all 216 frames at 1920 × 1080 and 24 fps. The ZIP contains the exported project, model, MP4, screenshots and test log. Run the editor directly with `--cinema-test-1080p <new folder>` for the project test alone.

The Windows Qt job uses `-Software` with the packaged editor. This downloads checksum-verified Mesa and FFmpeg builds into the test directory and runs a private copy with llvmpipe. Neither dependency is included in the installer.
