# Google draft consolidation — 2026-12-16

Base: codex/studio-recreate-branding-20261216 at 9b0bd8b151093a7a1549c87d376a0841d5c8ccd9.
Provenance: user supplied Google-generated Clone Mode, asset database and FPS drafts in chat. Adapt the path-safety ideas to existing interfaces, not a wholesale import of incomplete source.

## Verified change
FilesystemCloneStreamReader retains its existing API. Previously filesystem::relative() canonicalized an internal symlink before parent validation, permitting input through an alias. The new walk inspects lexical parent components including ancestors of the configured root, rejects symlinks and Windows reparse points, normalizes portable separators, and interprets candidate path bytes as UTF-8. Input validation is inside the noexcept exception boundary; bad stream state is rejected.

Linux GCC 14.2.0 actual tests:
- Original focused test: exit 0.
- Expanded test on original header: exit 9 (in-root symlink followed).
- Expanded test on repaired header: exit 0, strict C++20 warnings treated as errors.
- ASan/UBSan: exit 0 with ASAN_OPTIONS=detect_leaks=0. LeakSanitizer default failed due to executor ptrace restrictions; leak checking is not verified.

Commands from repository root:
```sh
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/clone_filesystem_stream_reader_test.cpp -o /tmp/mtb-clone-fixed
/tmp/mtb-clone-fixed
g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/clone_filesystem_stream_reader_test.cpp -o /tmp/mtb-clone-san
ASAN_OPTIONS=detect_leaks=0 /tmp/mtb-clone-san
```

Limitations: this is lexical/static path validation, not a race-proof sandbox (a concurrent filesystem mutation between checks and open remains possible). Native handle-relative no-follow traversal, Windows junction/UNC tests and full Windows build remain pending. No source deletion or licensing changes.

## Other drafts: reconciliation, not publication
- Shared AssetDatabase: existing sim_make::AssetCatalog uses EngineId/AssetKind/AssetState and has active catalog repair branches. Do not replace it with Google AssetRecord or TargetEngine. The Google storage draft deletes the old snapshot on rename error, loses tags/dependencies in SQLite, and has weak thread isolation. Introduce an adapter only after selecting the catalog branch and designing validated lossless snapshot storage.
- FPS: existing fps::SplitScreenRoster in codex/fps-split-screen-roster-20261216 (1f15fa1d52f524c942828fba25afb1e71492e0f3) already defines SessionRules and ViewportRect and supports balanced three-player tiling and reconnect seats. Google declarations conflict. Use the existing roster and checkpoint branches, integrate only compatible adapters. Google LAN code is truncated and does not authenticate peers; do not publish it as online functionality. Physics/LSR hook interfaces need failure propagation and actual collision checks.
- No changes to AppShell, Editor, CMake, CI, packaging, main or licence terms. No full build or runtime claimed.

## Asset catalog path policy (second focused repair)
Existing sim_make::AssetCatalog on the same base accepted trailing dots/spaces and reserved Windows device names during add/rename (regression exit 13). Reuse CloneSourceImporter::validate_relative_path, retaining catalog's 512-byte path limit and persisted enum values. Tests cover invalid names on both entry points, unchanged original record and UTF-8 names.
- Repaired test exit 0 with GCC 14.2.0 and flags below.
- Full -Werror compilation is blocked by 20 pre-existing misleading-indentation warnings in stage_objects.hpp and stage_physics_bridge.hpp; no edits to those files.
```sh
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -Wno-error=misleading-indentation WindowsNext/Tests/sim_make_asset_catalog_test.cpp -o /tmp/mtb-asset-fixed
/tmp/mtb-asset-fixed
```
This is not Shared AssetDatabase persistence or transaction integration. Preserve the separate catalog failure-hash changes during reconciliation.
