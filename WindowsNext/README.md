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

### Preview an imported character

1. Save the project. Open **3D model → Import .glb...** and select the character.
   [Trail](Source/Editor/resources/Trail.glb) is a small, original rigged example.
2. Select **Live runtime**. **GLB skin** switches between the imported surface
   and the mannequin. For an unrigged Y-up T-pose humanoid, enable **Auto-fit**
   to estimate weights from nearby limbs. Auto-fit is approximate.
3. Set **Height**, shoulder width or hip width to refit the binding. Click the
   viewport to move. Enable **Skeleton** and **Physics** to inspect the final
   pose, shoe contacts and collision volumes.

The preview uses the existing 52-joint runtime for gait, jumps, hand and foot
IK, and ragdoll recovery. It fits the selected mesh to that skeleton and uses
the authored weights for linear blend skinning. Upright collision uses a
height-matched capsule. Falling uses the joint bodies. The preview scales its
obstacles and tracks with the character and leaves the project scene, source
mesh and editable skeleton unchanged.

Use embedded GLB 2.0 triangle meshes with Y up, canonical MTB or common
humanoid/Mixamo joint names and one set of up to four influences per vertex.
Helper joints inherit the closest mapped ancestor. Unmatched joints with no
mapped ancestor disable skinning. Hover over the disabled control for details.

### Lighting in Live runtime

**PBR** enables the graphics renderer. Drag **Sun** to rotate the directional
light and toggle **Shadows** to compare the cast and self-shadows. Orbit behind
Trail to see the layered copper hair. Its strands use the base texture alpha.
The light follows the same world axes when you move the camera.

The renderer uses a GGX metallic-roughness model with a warm key light, sky
and ground fill, environment highlights and filmic tone mapping. It reads
glTF base color, metallic-roughness, normal, occlusion and emissive maps with
independent UV transforms. Opaque and alpha-cutout surfaces write depth.
Alpha-blended triangles draw back to front with depth testing, including
double-sided hair cards. Intersecting transparent triangles can show sorting
artifacts. Character shadows use a filtered light-space depth map and follow
the terrain, ledge and moving platform. The grid and physics overlays stay 2D.

Windows uses Direct3D 11 through Qt 6.9 QRhi. The Linux widget test uses
desktop OpenGL 4.3. Both can run on software graphics drivers. **Compute**
in the viewport badge means sparse morph blending, four-influence skeletal
skinning and normal reconstruction run in two compute passes. Lighting and
shadow draws share the resulting vertex buffer. Pose evaluation, IK, secondary
motion and transparent triangle sorting use the CPU. The final image is read
back for widget compositing. CPU skinning remains available without compute. The viewport badge
shows the active API or **CPU preview** when disabled or unavailable.
The preview bounds uploads to 32 million pixels, 512 textures and 2,048
primitives. To build the optional editor, install Qt 6.9 with its matching
Gui private headers and Qt Shader Tools. On headless Linux run the widget
test with a GLX display such as Xvfb to include graphics checks.

### Hair and clothing

**Hair + cloth** toggles the simulated ponytail and cape on Trail. For another
GLB, tag dedicated material primitives with `extras.mtbMotion` set to `"hair"`
or `"cloth"` on the glTF material. Model the attachment seam at the top in
Y-up bind space. The top 16% of hair and 4.5% of cloth are pinned. Mobility
increases towards the bottom. Untagged geometry keeps normal skinning.

The 60 Hz solver applies gravity, wind, damped inertia, triangle edge constraints
and collision against body capsules, solids and terrain. It uses skinned targets
for loose vertices and passes their displacements to the compute shader. This
is an approximation without self-collision or strand-to-strand contact. Pause
preserves the state. Rewinds, scene changes and discontinuous seeks reset it.

### Character benchmark

Run `character_benchmark.exe --output results.json` from a terminal in the
Windows package, choosing a writable output location. The benchmark requires
a recognized hardware adapter by default. `--allow-software` permits diagnostic
runs on other adapters. Check the reported adapter and `hardware_verified`
field before comparing devices.

Both runs use the same PBR shaders and shadows. The CPU deformation run
feeds CPU vertices and normals to the renderer. The compute run uses the
device buffers. Each measures 240 frames after 60 warm-up frames at 1.2,
1.8 and 3.2 m. `--quick` uses 32 measured and 8 warm-up frames per case.
Timings include the animation, physics, 1280 × 720 rendering and image
readback. They exclude window presentation and are specific to Trail.

### Textures, clips and morphs

Both views sample embedded PNG and JPEG base-color textures using the material's
UV set, base color, wrap modes and texture transform. Toggle **Texture** in the
live view to inspect the material factors while preserving alpha coverage.
The static viewer and CPU fallback use simplified two-sided shading and
screen-door transparency. External assets and compressed geometry are unsupported. The animation limit is 200,000 vertices and 400,000 triangles.

Choose **Wave** or **Scan** on Trail, or select a clip from another GLB. The
clip loops at the simulation speed. Use its time slider to pause and scrub
the clip independently of the terrain timeline. **Runtime only** clears the
animation layer. Reset restarts the scene and clip together.

- Local rotation, translation and scale keys on mapped joints layer over the
  procedural pose. Clip playback is in place. Physics owns root travel, IK
  keeps planted legs and climbing limbs on their supports, and ragdolls take
  priority over skeletal keys. Step, linear and cubic spline curves are supported.
- **Morph** lists position targets, including sparse targets. **Auto** follows
  animated weights or the model's defaults. Drag the slider for a manual
  override from 0 to 100 percent. Re-enable **Auto** to restore that target.
  Morph displacements are applied before skinning. Surface normals come from
  the final triangles. The preview leaves collision dimensions unchanged.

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
