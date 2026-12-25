# GLB model preview

The character model viewer and local AI approval dialog use the same preview.
Focus the preview and use **M** to compare the imported material with a metal
override, **L** to move the key light, or **S** to toggle self-shadows and the ground shadow.
Drag to orbit, Shift-drag to pan, scroll to zoom and double-click to reset
the camera. These controls leave the imported bytes unchanged.

The top label identifies the renderer. Windows tries hardware DX12 first,
then DX12 WARP (software). Qt uses the CPU fallback on other platforms or
after a rendering failure. A DX12 frame is rendered offscreen, copied to Qt
after fence completion and composited with the background and controls.
Indexed DX12 drawing preserves all triangles up to one million triangles and
one million shared vertices. For meshes above either budget the caption shows
the sampling interval. The CPU fallback displays at most 120,000 triangles.
DX12 targets are limited to 2,048 pixels per side.

On Windows open **Lighting** in the upper right of a loaded preview.
The controls apply only to this preview.

| Control | Shortcut | Effect |
| --- | --- | --- |
| Open HDR panorama | Menu | Load a local equirectangular Radiance RGBE panorama for diffuse lighting and reflections |
| Rotate panorama | `R` | Turn the light and reflections from the panorama by 30 degrees |
| Use studio lighting | Menu | Return to the built-in studio |
| Darker, brighter, reset | `[`, `]`, `0` | Change exposure in half stops from −5 to +5 EV |
| Choose skin material | Menu | Apply skin to the whole model or one glTF material, identified by its name and number |
| Skin shading | `K` | Compare a warm dielectric finish with a wider red diffuse lobe and soft backlighting |
| Ambient occlusion | `O` | Toggle baked material occlusion and a twelve-sample camera depth pass |
| Anti-aliasing | `A` | Toggle up to four samples per display pixel within the target size limit |

The editor uses native resolution during orbit and pan. It restores supersampling
on release and reuses the last rendered frame when the preview is unchanged.
With exactly two samples across and two down, a DX12 pass premultiplies
alpha and averages each 2 × 2 block before readback. This cuts the pixel
payload by 75% (row alignment can affect the allocated buffer size).
At fractional scales the editor still uses Qt to downsample.

The skin preset approximates light scattering on the selected surfaces.
At grazing angles the shader uses light-space depth separation to soften
shallow self-shadowing across adjacent triangles. Deep blockers retain
their shadows. This is an approximation in normalized model space.
It preserves albedo detail and does not identify skin regions automatically.
Screen-space occlusion uses only geometry visible to the camera.
The renderer uses smooth float glTF normals transformed by the inverse transpose
of each node, with geometric normals for missing or unusable data.

Use a standard `-Y +X` Radiance `.hdr` or `.rgbe` image up to 8192 × 4096
and 128 MiB. Flat RGBE and scanline RLE are supported. The reader keeps a
256 × 128 linear panorama and seven filtered levels for rough surfaces.
Nine spherical harmonic terms represent diffuse lighting from the panorama.
The key light and its shadows remain separately adjustable. The display
is tone-mapped to SDR. Invalid selections preserve the previous lighting.

DX12 uses a depth buffer and two-sided shading. Lighting combines a
directional key, sky fill, rim and roughness-dependent specular response.
A 1024 × 1024 light-space depth map uses nine weighted comparisons per
pixel. Each tap estimates the receiving triangle’s depth at the center of
the shadow texel to reduce false shadows on sloped surfaces. A separate projected silhouette grounds the model.
The default reflection shader approximates a studio with sky, floor and softboxes.
It uses the viewing angle, metallic factor and roughness to vary reflection
strength and blur. It does not trace other objects in the scene.

The viewer reads opaque glTF base color, metallic and roughness factors.
DX12 reads embedded PNG and JPEG base color, normal, occlusion and
metallic-roughness maps on TEXCOORD_0. Occlusion uses red, roughness uses
green and metallic uses blue. Shared images are decoded once. The strength
setting controls how much baked occlusion affects indirect lighting. The sampler uses
repeat wrapping and trilinear filtering. Screen-space UV derivatives select
the mip levels to reduce shimmer in distant patterns. Mips average base
colors in linear light and preserve linear normal and material data.
When an image supplies both color and data, the two views share the original
pixels and use separate lower levels. The 64 MiB input limit excludes mips.
Tangents are derived from the triangle and its UVs. Missing maps and
degenerate UVs fall back to material factors or geometric normals.
The loader never fetches external images. Each dimension is limited to
8,192 pixels, with up to 64 referenced images and 64 MiB decoded per model.
Additional UV sets, texture transforms, transparency and skinning remain
unsupported. The CPU fallback uses factors, simpler lighting and an ellipse.

Run the native pixel checks from a Windows developer shell at the repo root.

```powershell
cmake -S WindowsNext -B build-model -A x64 -DBUILD_TESTING=OFF
cmake --build build-model --config Release --target dx12_model_test
.\build-model\Release\dx12_model_test.exe
```

This test uses WARP. The Windows Qt editor self-test also loads a synthetic
bronze GLB and a patterned enamel GLB. It checks that the two maps independently
change the rendered pixels and captures the finishes in its report.

## Measuring preview performance

The renderer copies static geometry, texture and panorama buffers to DX12
default heaps once per upload, keeping staging buffers until the fence
completes. It can still draw from upload memory if the allocation fails.
Position-only shaders draw depth maps and the ground silhouette.

Material and exposure edits reuse both depth maps. Changing the key light
updates shadow depth only. Zoom, pitch, pan and resize update camera depth
only. Yaw or new geometry invalidates both.

Press **T** or choose **Show render timings** from Lighting. The overlay
reports the last DX12 draw at the indicated internal resolution. Queue
timestamps separate staging, clears and depth passes from shading
(including ground shadow and GPU resolve) and the copy to readback memory. Cached repaints keep the last
measurement. CPU processing, Qt downsampling and display time are excluded.

The test above also measures a 131,072-triangle grid at 640 × 480 with
shadows and ambient occlusion. It discards three warmup draws and reports
median and 95th-percentile queue time for 12 WARP draws. To measure 60
draws on physical hardware, run the following command on a Windows GPU host.

```powershell
.\build-model\Release\dx12_model_test.exe --hardware
```

Both modes also time paired skin and exposure edits with and without
forced depth redraws. They alternate draw order, require byte-identical
results, and report medians. These measurements isolate depth reuse and
do not estimate the frame rate during orbit.

This mode fails if no hardware adapter is available. WARP runs on the CPU
and its measurements cannot predict hardware frame rates.
