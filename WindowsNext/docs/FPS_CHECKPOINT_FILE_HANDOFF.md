# FPS Engine: campaign checkpoint local file adapter (2026-12-16)
Stacked on #55 base 017ec224bad2acbcaa7fa06afd00a1a9ddf28d92. Reuses existing Source/AppShell/atomic_file.hpp unchanged; exact codec, campaign progress and atomic helper fetched at base.

## Delivered
Bounded binary read and save using shared staging and caller-supplied replacement. Encode before write, flush/close temporary and delegate replacement to existing helper; rejects nonabsolute paths, nonregular final targets/final symlinks, oversized/truncated/invalid checkpoint data. Host must choose trusted project-contained path, serialize writers and supply platform-appropriate atomic replacement. No parent-path sandbox or hostile-race protection, no fsync/power-loss guarantee, no automatic backup rotation. Explicit separate recovery copy can be saved and loaded by the host. Existing checkpoint data is not modified by validation or compliant replacement failure.

## Verification
Strict GCC C++17 and C++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror compile/test exit 0. ASan/UBSan C++20 exit 0 with leak detection disabled. Tests use real local temporary files and POSIX filesystem rename, validate roundtrip and replacement, injected replacement failure leaves previous file and cleans staging, invalid checkpoint/relative/directory/missing input, truncated and oversized rejection with previous mission state intact, explicit recovery copy and maximum-size record. Final symlink rejection checked when creation supported. No Windows rename, concurrent writers or power-loss tests.
Reproduce: g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/fps_campaign_checkpoint_file_test.cpp -o /tmp/mtb_fps_file_test && /tmp/mtb_fps_file_test

## Handoff
Review #53/#55 first, register CMake focused test. Connect project's trusted save-path policy and current verified Windows atomic replace implementation, coordinate backup rotation and checkpoint bundles for world/player/media. Validate Windows failures and real gameplay. No AppShell, Editor, CMake, CI, packaging, registry, main or existing source modified.
