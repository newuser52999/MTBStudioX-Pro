# MTBStudioX Pro hybrid 3D provider integration

This is an independent C++17 contract layer only; no actual mesh-generating inference or full Windows AppShell integrations have been verified.

The registry identifies nine optional provider IDs: ForMesh3D, Hunyuan3D-2, img2threejs, Stable DreamFusion, Unique3D, TripoSG, Magic123, TRELLIS.2 and Hunyuan3D-2.1. Both new version-specific providers are deliberately unapproved, uninstalled and disabled; see TRELLIS2_HANDOFF.md. Per-provider feature selection, hardware readiness and license gates apply. Restricted/unknown licences are disabled until separately approved; user approval of MTBStudioX Pro alone cannot override upstream licences.

Core implementation:
- `provider.hpp`: provider/task/device and licence eligibility; disabled until opt-in.
- `generation.hpp`: Character Generator, Stage Generator, Clone Fusion job contract and injected worker callback.
- `glb.hpp`: bounded GLB v2 container signature/version/chunk checks. This does **not** validate internal glTF JSON, mesh geometry, textures, embedded images, or malicious extensions.
- `asset_staging.hpp`: stage checked bytes, require approval, and call an injected AssetDatabase-like sink. **The sink is a mock boundary, not a persistent asset store.**
- `test.cpp`, `generation_test.cpp`, `glb_test.cpp`, `new_providers_test.cpp`, `asset_staging_test.cpp`: isolated CTest targets.

Local test command: `cmake -S integrations/GeometryProviderRegistry -B build/geometry -DCMAKE_CXX_FLAGS="-Wall -Wextra -Werror" && cmake --build build/geometry && ctest --test-dir build/geometry --output-on-failure`.

2026-12-12 test environment: Linux GCC 14.2 / CMake, all five independent CTest targets passed (see local build record). Windows AppShell, model weights, inference output, real AssetDatabase, arbitrary GLB mesh safety and AMD/NPU accelerators are not yet tested.

A small C++20 sparse attribute predictor adapted from Microsoft TRELLIS.2 is separately included under its MIT notice; see TRELLIS2_HANDOFF.md. No third-party model weights or inference runtimes are vendored. Preserve MTBX physics, MTB LSR and original project files; the optional providers should attach only through checked worker/adapters and stage/preview/approval flows. Respect each upstream project's specific code/model/dependency licences, geographic restrictions and attribution.
