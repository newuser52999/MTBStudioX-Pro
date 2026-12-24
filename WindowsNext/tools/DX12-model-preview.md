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
The preview samples meshes above 120,000 triangles and caps DX12 targets at
2,048 pixels per side.

DX12 uses a depth buffer and two-sided face normals. Lighting combines a
directional key, sky fill, rim and roughness-dependent specular response.
A 1024 × 1024 light-space depth map with nine comparison samples shades
occluded surfaces. A separate projected silhouette grounds the model.
The reflection shader approximates a studio with sky, floor and softboxes.
It uses the viewing angle, metallic factor and roughness to vary reflection
strength and blur. It does not trace other objects in the scene.

The viewer reads opaque glTF base color, metallic and roughness factors.
DX12 also reads embedded PNG and JPEG base color and tangent-space normal
maps on TEXCOORD_0. The sampler uses repeat wrapping and bilinear filtering.
Color is decoded from sRGB before filtering. Normal data stays linear.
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
