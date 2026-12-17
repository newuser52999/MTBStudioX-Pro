# FPS player checkpoint codec and local file adapter (2026-12-16)

Refresh 5 module 12, based on #57 67e496a3dc67a3399ca0387c5e5de600a24f078c. Five Core codec/state dependencies and both file-helper dependencies verified byte-for-byte at that revision. New files only.

## Deliverable
Version-1 fixed 318-byte little-endian player checkpoint. Explicit IEEE-754 binary64 representation, IDs/revisions, vitals/timers, position, eight bounded optional inventory slots, selected slot, checksum. Fixed length and canonical empty slots; reject invalid schema, IDs, numbers, inventory, impossible vital combinations, truncation, trailing bytes and accidental corruption. FNV-1a is not authentication. Uses existing campaign file path validation and AppShell atomic helper unchanged. Host supplies trusted project-contained path, serialized writes and compliant platform replacement. No fsync, automatic backup rotation or hostile path-race guarantee. Loading outputs a validated record only; actual restoration requires the existing host rule/catalog/world/identity validation. Existing mission format unchanged.

## Local verification
GCC 14.2.0 Linux strict C++17 and C++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror: player checkpoint file, player checkpoint and campaign checkpoint file tests each compiled and ran successfully (six runs). C++20 ASan/UBSan new test passed with ASAN_OPTIONS=detect_leaks=0. Tested 318 truncated sizes, 2544 single-bit changes, checksum-repaired invalid schema, full 8-slot record, exact byte roundtrip and transactional restore, real file replacement, injected replacement failure preserving previous file and staging cleanup, explicit separate recovery file, trailing/truncated/missing/relative/directory failures. POSIX rename only; no Windows verification.
Reproduce: g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/fps_player_checkpoint_file_test.cpp -o /tmp/fps_player_checkpoint_file_test && /tmp/fps_player_checkpoint_file_test

## Handoff
Register test and wire Windows host replacement provider. Next: bounded campaign and multiple player records in one atomic session bundle, with consistent mission/checkpoint IDs, exact participant matching and transactional application. World/media/velocity/orientation and online reconnect remain future host integration. No CMake, CI, Editor, AppShell, packaging, main or other existing files modified.
