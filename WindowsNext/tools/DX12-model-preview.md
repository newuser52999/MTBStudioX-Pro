# GLB model preview

The character model viewer and local AI approval dialog use the same preview.
Focus the preview and use **M** to compare the imported material with a metal
override, **L** to move the key light, or **S** to toggle the ground shadow.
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
Shadows project the mesh onto a horizontal plane at the model base. There is
no self-shadowing. The viewer reads opaque glTF base color, metallic and
roughness factors. Texture maps, transparency, normal maps and skinning are
outside this preview. The CPU fallback uses simpler lighting and an ellipse.

Run the native pixel checks from a Windows developer shell at the repo root.

```powershell
cmake -S WindowsNext -B build-model -A x64 -DBUILD_TESTING=OFF
cmake --build build-model --config Release --target dx12_model_test
.\build-model\Release\dx12_model_test.exe
```

This test uses WARP. The Windows Qt editor self-test also loads a synthetic
bronze GLB, exercises the controls, and captures both finishes in its report.
