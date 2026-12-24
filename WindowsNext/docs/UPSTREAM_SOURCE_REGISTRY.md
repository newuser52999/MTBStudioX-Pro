# Upstream source registry

2026-12-14: repository metadata access verified for all eight upstreams. This is a reference registry, not an installed dependency manifest.

| Upstream | Intended use | License review |
|---|---|---|
| https://github.com/qt/qtbase | Optional editor frontend, Qt 6.9 prototype | LGPL-compatible modules only; dynamic linking and corresponding source obligations |
| https://github.com/g-truc/glm | Math | Verify selected version license |
| https://github.com/libsdl-org/SDL | Input | Zlib metadata; verify selected version |
| https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK | Optional AMD rendering | Review selected SDK components and binaries |
| https://github.com/KhronosGroup/Vulkan-Samples | Reference examples only | Apache-2.0 metadata; review sample assets separately |
| https://github.com/assimp/assimp | Asset import | Verify selected version and bundled dependencies |
| https://github.com/mackron/miniaudio | Audio | Verify selected version license |
| https://github.com/hexgrad/kokoro | Optional local voice | Apache-2.0 repository metadata; review weights, voices and dependencies separately |

Owner requires commercial-use-compatible free dependencies, offline-first operation, no paid APIs, and lightweight exported games and movies. Before adopting any source, check existing integrations, pin exact revisions, record licenses and notices, add focused tests and coordinate CMake/AppShell changes with Claude. Keep Qt out of standalone runtimes where practical. Do not vendor all upstreams indiscriminately. No library was downloaded, compiled or wired by this registry change. Qt frontend location and combined Windows build remain unverified.
