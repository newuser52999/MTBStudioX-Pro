# FPS Engine: campaign checkpoint codec (2026-12-16, Refresh 5)
Stacked on PR #53 base 4e18b36191124f0f80b736fdf5edea63dc7d9d1a. Retrieved exact campaign header and verified current FPS PRs before development; no duplicate work from latest scheduled Refresh 5 report.

## Delivered
Versioned, explicit little-endian binary encoding for trusted campaign checkpoints. Fixed bounded buffer (maximum 1,138 bytes for 64 objectives), no dynamic storage, size and version validation, FNV-1a corruption checksum, exact mission schema restoration through CampaignProgress::restore. Rejects truncation, extra bytes, corrupt checksums, invalid booleans/counts, wrong mission/revision and impossible progression without changing live campaign. Encoding invalid checkpoint leaves destination unchanged. Checksum is NOT authentication; host must authenticate untrusted data. No file I/O/atomic durable writes, world/player inventory data, network transport or actual split-screen gameplay. Future formats need explicit version migration.

## Verification
GCC strict C++17/C++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror builds and tests exited 0. C++20 ASan/UBSan -g -O1 -fsanitize=address,undefined -fno-omit-frame-pointer tests exited 0 with ASAN_OPTIONS=detect_leaks=0 (leak detection disabled). Tested 101 truncations, 808 single-bit corruptions of 101-byte sample, exact byte order/roundtrip, malformed valid-checksum flags and counts, incompatible mission revision, atomic failures, and maximum-size 64-objective record.
Reproduce: g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror WindowsNext/Tests/fps_campaign_checkpoint_codec_test.cpp -o /tmp/mtb_fps_checkpoint_test && /tmp/mtb_fps_checkpoint_test

## Handoff
Review #53 first. Register focused test in Claude-owned CMake. Connect trusted local save-file adapter (atomic replacement and backups) and full campaign/player/world/media state; host/network authentication and transport epoch on restore remain external. MSVC/CTest and live runtime remain pending. No existing source, AppShell, Editor, CMake, CI, packaging, registry, or main modified.
