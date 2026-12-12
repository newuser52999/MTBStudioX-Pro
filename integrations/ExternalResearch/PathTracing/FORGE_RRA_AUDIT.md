# The Forge and Radeon Raytracing Analyzer review (2026-12-12)

## Source repositories reviewed
- https://github.com/ConfettiFX/The-Forge (Apache-2.0, master, last pushed 2026-08-27)
- https://github.com/GPUOpen-Tools/radeon_raytracing_analyzer (MIT, main, last pushed 2026-10-06)

## The Forge
Reviewed README.md, LICENSE, and Common_3/Graphics/Interfaces/IGraphics.h.

### Suitable reference concepts
- Multi-API renderer abstraction for DX12 and Vulkan, with explicit backend-specific capabilities and resource states.
- Graphics/compute/transfer queue separation.
- Optional GPU profiling, asynchronous resource loading, visibility-buffer/ray tracing examples.
- Modular platform support. Do not automatically integrate its entire codebase into WindowsNext, which has its own small DX12 engine and selectable interfaces.

### Critical constraints
- The public repository is Apache-2.0; bundled third-party packages have their own licenses.
- The README states that console platforms need additional commercial/accredited-developer arrangements.
- The README identifies scene/resource-streaming parts and advanced global illumination middleware that are not included publicly; don't claim they can be copied or bundled.
- The README says development continued at codeberg.org/The-Forge after v1.63; GitHub may not contain the latest code.
- No The Forge source copied here and no backend replaced.

## Radeon Raytracing Analyzer (RRA)
Reviewed README.md, BUILD.md, LICENSE.txt, repository tree.
- RRA is an AMD developer diagnostic/visualization application for DX12/Vulkan BVH and ray traversal data, **not** a ray-tracing renderer or runtime library.
- README lists RX 6000/7000/9000 series, Windows 11, and Ubuntu 24.04 with Vulkan restrictions.
- Capturing acceleration-structure data requires structures rebuilt each frame; ray histories require rebuilt command buffers each frame, according to README. Do not change production rendering to force costly capture requirements without explicit diagnostic mode.
- Building RRA itself requires Qt6 and additional dependencies. There is no need to bundle it with MTBStudioX Pro.
- RRA source MIT and accompanying NOTICES.txt applies if importing any code. No RRA source copied here.

## Implemented in WindowsNext
- Vendor-neutral graphics diagnostics contract with DX12/Vulkan/other backend and optional external RRA status.
- RRA integration defaults off and requires explicit user opt-in plus capture prerequisites.
- No simulated or fabricated RRA trace collection, driver capability detection or executable discovery.
- Regression tests for absent external tool, opt-in and allowed backend.

## Next implementation
- Wire diagnostics UI; optional developer button that launches user-configured installed RRA executable, not automated trace collection.
- Instrument DXR acceleration builds with capture-safe reconstruction setting, explicitly opt-in.
- Maintain original MTB LSR physics, scene and rendering APIs separate from third-party tools.
