# img2threejs reconstruction workflow (optional)

Source: https://github.com/img2threejs/img2threejs
Reviewed 2026-12-12; Apache License 2.0. Tooling is a Node >=18 / Python >=3.10 AI-agent skill and associated runtime, **not** an image-to-3D generative checkpoint or a native C++ SDK.

The upstream describes a staged reference-to-Three.js reconstruction workflow: blockout, structural, form, material, surface, lighting, interaction and optimization, with feedback and validation gates. It also has deterministic Three.js mesh-export scripts for geometry/buffers. It can complement Hunyuan3D-2 and ForMesh3D for review and scene reconstruction, rather than replacing native stages or MTV LSR. It installs skill/plugin host integrations: do NOT automatically run `npx --yes ... install` or write users' agent profiles from MTBStudioX Pro.

Proposed adapter: user-owned image(s) -> reconstruct scene with explicit opt-in, original editing controls and licensed toolchain -> export mesh via reviewed local Three.js output -> validate GLB/OBJ and provenance -> 3D preview -> import into project. Preserve source references without claiming 100% likeness or guaranteed quality. Treat third-party agent APIs, npm dependencies, plugins and asset copyrights separately.

Status: licensed reference registered; no code vendored, no agent plugins installed, no runtime wiring verified.
