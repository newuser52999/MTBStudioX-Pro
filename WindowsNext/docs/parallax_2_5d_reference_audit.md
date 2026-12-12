# 2.5D scene authoring reference audit — 2026-12-12

## PortalInk
Repository: https://github.com/brownhci/PortalInk (main).
A browser-based SVG storytelling editor for parallax 2.5D drawings, pan/zoom, drawn-stroke portals that transition to saved views and loopable visual navigation.
License: **Gratitude License Non-Commercial**, Copyright 2024 Brown University. The terms prohibit incorporation into commercial products/services and contain an email/gratitude condition for permitted redistribution.
Runtime uses JavaScript/web technologies and Firebase for saving drawings. This conflicts with MTBStudioX Pro's commercial-distribution goal and local-first default.
**Decision:** Design reference only. Do not copy its source, SVG examples, frontend, portal logic, or assets; do not bundle Firebase or make cloud mandatory. Independent camera bookmarks/portal transitions could be implemented later.

## parallax-maker
Repository: https://github.com/provos/parallax-maker (main).
Python/Flask backend and Svelte frontend; supports depth segmentation, image slicing/cards, inpainting, 3D glTF export and camera preview. README mentions local models requiring downloads and optional external AI services.
License: **GNU Affero General Public License v3 (AGPL-3.0)**. Incorporating its code in a closed-source commercial application could create copyleft obligations, and offering modified software over a network can trigger additional source-sharing requirements.
**Decision:** No source/code/asset import or runtime dependency. Reference user-authored depth cards, local camera projection and future independent glTF export. Any later optional external tool integration needs a separate license review.

## Diorama
Repository: https://github.com/leduardo99/diorama (main).
A TypeScript/Node-based 2.5D asset authoring and export workflow: code-defined 3/4-view props, rigged characters, directional sprite sheets, atlas JSON, animation events, local viewer, export tests, and separated project/source/export/review directories. README currently requires Node 26+ and Chromium for rasterization.
License: **MIT** (Copyright 2026 Diorama contributors), with separate dependencies and licenses listed in THIRD_PARTY.md, including browser, UI and package dependencies. The README describes deterministic output and 1/4/8-direction exports.
**Decision:** Favor original MTBStudioX Pro sprite atlas manifests, project-local asset workflows, directional previews, and deterministic export verification. Avoid pulling in TypeScript/Node/Chromium runtime unnecessarily. Do not copy code or bundled samples; if any source is ever imported, preserve required MIT notices and audit dependencies.

## Independent MTBStudioX Pro module
- `WindowsNext/Source/Core/parallax_rig.hpp`: original C++17 depth layers with stable IDs, camera pan/zoom offsets and draw ordering.
- `WindowsNext/Tests/parallax_rig_test.cpp`: unit regression for depth, movement, zoom, invalid input, and removal.
- `WindowsNext/CMakeLists.txt`: registered `parallax_rig_test`.

The parallax component has no web service, external model, external art, or third-party runtime dependency. It is a math/data helper **not** a finished renderer, level editor or asset-exporter.

## Next
Connect parallax rig to Stage Generator and MTB LSR draw list; add independent sprite sheet atlas data and validation for 1/4/8-facing authored sprites, then project asset database and export.
