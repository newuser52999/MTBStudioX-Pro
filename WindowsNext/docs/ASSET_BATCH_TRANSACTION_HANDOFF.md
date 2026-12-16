# Asset catalog atomic batch registration — 17 Dec 2026

Base: codex/google-draft-consolidation-20261216 at b4ef7d547677a57f762fc43ddf871eb57ea4d377 (PR #73).
Provenance: owner supplied Google SharedAssetDatabase drafts requesting atomic Studio Recreate imports and rollback. Reconciled against existing sim_make::AssetCatalog instead of introducing incompatible AssetRecord, TargetEngine or storage classes.

New add_batch validates metadata, portable source paths, existing/new ID uniqueness, and capacity before constructing a replacement vector. On validation or allocation/copy failure, leaves original records and pointers untouched. Successful batch may invalidate record pointers as with normal add. Empty is a successful no-op. Preserves catalog semantics: paths/hashes may repeat, no new ID generation, no implicit deduplication, no enum or on-disk format changes. Expected linear validation using transient ID set; one staged vector copy. Max 100,000 records. This operates on the existing owning project thread, not a thread-safe multi-writer DB.

Tests (GCC 14.2 Linux): expanded existing catalog test exit 0; verifies rollback on invalid/path/duplicate IDs, empty no-op, success across engines, metadata preservation, 100,000 record limit and oversized batch rejection. ASan/UBSan exit 0 with leak detection disabled. Strict warnings except pre-existing 20 misleading-indentation warnings in stage_objects.hpp and stage_physics_bridge.hpp (demoted; those files untouched).

Commands from repo root:
```sh
g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -Wno-error=misleading-indentation WindowsNext/Tests/sim_make_asset_catalog_test.cpp -o /tmp/mtb-asset-batch
/tmp/mtb-asset-batch
g++ -std=c++20 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror -Wno-error=misleading-indentation WindowsNext/Tests/sim_make_asset_catalog_test.cpp -o /tmp/mtb-asset-batch-san
ASAN_OPTIONS=detect_leaks=0 /tmp/mtb-asset-batch-san
```

Next: wire batch registration into project loading/import workflows only after reviewing active persistence and generation-guard branches. No files are created/deleted by this API; disk atomicity, dependency remapping, durable SQLite storage, synchronization, Windows regression and full runtime build remain outstanding. Do not overwrite separate failure-hash work. No AppShell, Editor, CMake, CI, packaging or licence changes. Do not merge automatically.
