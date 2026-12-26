# Character cinema in the Qt editor

## Design a character

In **Character Studio**, start with **Apply body type** or use a seed and **Generate**. Then refine your character in the five tabs. Type an exact value or drag a slider. A drag previews live and makes one undo step on release.

| Tab | What you can edit |
| --- | --- |
| Body | Height from 1.2 to 2.4 m, build, mass, muscle, fat, chest, waist, hips, shoulders, arms, leg proportions and arm length |
| Face | Oval, round or angular starting shapes, 11 facial measurements, iris size, eye tilt, brows, freckles, blush, melanin, redness and skin, iris and lip colours |
| Hair | Sweep, bob, curls, ponytail, top knot, buzz or bald, with root colour, dark pigment, copper, highlights, length and volume where applicable |
| Outfit | Four tops, three bottoms, three footwear styles, glasses and scarf, fit, stripe width and garment colours |
| Mood | Smile, frown, independent blinks, brow movement and mouth opening |

Under **Face**, **Human anatomy** uses an adapted MakeHuman head with eyelid and mouth deformations. Turn it off for the original stylized look. The choice travels with the project and applies to new Cinema takes. Both designs use procedural hair and clothing.

Drag in **3D preview** to turn the character. Scroll to zoom and double-click to reset. Switch between **Portrait** and **Full body** and inspect materials under studio, sunset or cool light. These lights are for inspection. Cinema uses its own scene lighting. Save the project to retain your design.

### Reproducing a shape

Enter a seed from 0 through 18446744073709551615. **Generate** records the seed as text so project JSON preserves every bit. Reuse the same body type, seed and variation to reproduce the generated measurements. A variation of zero gives the selected body preset and neutral face. Hair, clothing, colours and expressions remain editable. Old projects retain their stored measurements, although generating again with an old seed now produces a different shape.

The generator uses independent SplitMix64 counter ranges for body and face. A bounded inverse-normal lookup and integer accumulation mix six body and seven facial principal components. These components describe controls fitted to ten authored examples per group. They are not a scan-based human population model. Run `python tools/CharacterStudio/fit_priors.py` with NumPy to rebuild the checked-in basis. Changing this basis changes seed results.

The rig uses the chosen body proportions to scale stride and solve two-bone foot contact. Chest, waist and sleeve dimensions adjust relaxed arm clearance. The native vertex shader, shadow pass and GLB share two-bone skin weights around the elbows, knees and waist. Pigment controls are baked into vertex colours for portable playback. The design preview uses a relaxed pose.

## Animate and export

1. **Studio character** uses your saved proportions, appearance and current expression on the 52-joint locomotion rig. Facial controls set a fixed expression for the take. Hair and clothing move with the skeleton. Choose **Ember suit**, **Polar suit** or **Lagoon suit** for the explorer. Select **Show face** to remove the helmet and enable the explorer’s separate textured head and blink animation. When publishing the open-face explorer, include the [LPS Head credit](../Source/Editor/THIRD_PARTY_NOTICES.txt). In the Stage Studio play test, press **H** to switch between the two baked explorer appearances. Existing projects retain their selected look. Imported GLBs, manual Rig / Skeleton poses and Motion Studio keys are separate from this procedural character.
2. Open **Character cinema** from Character Studio or Movie Studio. Choose the look, gait, playback rate and output size from 360p through 8K UHD. 4K uses 3840 × 2160 and 8K uses 7680 × 4320. The preview stays at 640 × 360. The film is rendered at the selected size. Use Play or scrub to inspect the shot. Edit the shot list or append a shot. Each item gives the camera and number of frames, for example `wide:72,portrait:48,reveal:96`. The four moves are wide, portrait, track and reveal. Each shot lasts at least two frames. A take supports 32 shots and 720 frames at 24 fps.
3. **Add animated GLB** creates a skinned model. **Render to timeline** also creates a silent H.264 MP4 and appends individually editable shot clips after the last video clip. The character and film are under `Assets/Cinema/Take-…` in the project. The 3D model tab displays the bind pose. Open Movie Studio to play, scrub, split or move the clips. **Import MP4** adds an existing video at its detected duration.
4. Save the project to retain the settings and timeline. Undo removes the take from the catalog and timeline in one step. The files stay on disk for redo and backups. Export Package includes the registered files.

## Dependencies

The Qt editor builds the character runtime and embeds the cinema shader. No Python, model download or separate character application is required. Use Qt 6.4+ with Widgets and OpenGL, CMake 3.21+ and C++20. Character Studio’s design preview runs on the CPU. Cinema preview and rendering need a desktop OpenGL 3.3 driver. The Windows installer and portable ZIP include FFmpeg and ffprobe. Extract the whole ZIP before launching. The editor only starts the helpers in its own `media` directory. No system installation, PATH change or runtime download is needed. Non-Windows development builds use FFmpeg with libx264 and ffprobe on PATH.

The Windows build uses the MTBStudioX FFmpeg 9.1 AMD/CPU archive pinned in `Source/Editor/ffmpeg_pin.cmake`. For offline builds supply `-DMTB_FFMPEG_ARCHIVE=C:/downloads/mtbstudiox-ffmpeg-9.1-amf-cpu-win64.zip` to CMake. See THIRD_PARTY_NOTICES.txt and `tools/ffmpeg/README.md` for source commits and licensing.

Hardware OpenGL draws the scene when available. The editor tests a frame at the requested size before selecting AMD AMF or Intel Quick Sync on Windows. If hardware H.264 encoding is unavailable, libx264 encodes on the CPU. 8K often needs this fallback. The renderer disables multisampling at 8K to limit graphics memory. Windows playback uses a scaled FFmpeg frame when Media Foundation cannot decode a clip. The editor verifies size, H.264, pixel format, frame rate, dimensions and decoded frame count before committing the take. The video size limit is 128 MiB. Windows video playback and import use Media Foundation. Windows N editions need the Media Feature Pack.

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

## Windows verification

For installation and testing in one step, download **MTBStudioX-Cinema-GPU-Setup-x64** from a successful Windows Qt editor run. Extract the ZIP and run **MTBStudioX-Cinema-GPU-Setup.exe**. The [setup guide](../../tools/CinemaSetup/README.md) covers installation, playback, hardware checks, results and command-line options.

Double-click **Test Cinema GPU.cmd** beside the editor. It runs the packaged editor at 1080p, 1440p, 4K and 8K, then opens a local folder containing the test reports, projects, screenshots and exported films. No results are uploaded. The first three tests use 216 frames and the 8K test uses 24 frames across three shots. The reports identify the OpenGL renderer and H.264 encoder separately. An unknown or software renderer fails this hardware check. A report can show GPU rendering with CPU encoding.

For a single test, the switches are `--cinema-test-1080p`, `--cinema-test-1440p`, `--cinema-test-4k` and `--cinema-test-8k`, each followed by a fresh directory. The verification script accepts `-Resolution 1080p`, `1440p`, `4k` or `8k`. It clears the encoder search path and verifies the downloaded portable application with the bundled binaries. Hosted Windows runners without GPU adapters use a temporary copy with checksum-verified Mesa llvmpipe. That driver is excluded from the installer and portable ZIP.

The standalone GPU test attempts all four resolutions even if one fails. It returns the first failure code. If a hardware encoder fails after its initial probe, Cinema discards the partial clip and retries once with libx264 using the same OpenGL renderer. A recovered export records the failed encoder and reason on the **Encoder fallback** line. Rendering errors and cancellation do not trigger this retry. Only a verified MP4 is published.
