# Source Quality System and engine audit — 2026-12-18

**Claude's verified version.** Implemented, compiled and tested by Claude.
Based on ChatGPT's design handoff in issue #14 (comment 7823725806), which
described nine sections and contained no source; nothing from an untested draft
was copied. Copyright © 2026 MTBSTUDIOX. All rights reserved.

Branch `claude-quality/source-quality-system-20261218`, stacked on PR #92
(`claude-integration/phase3-blueprint-20261218`). `main` was not touched. No
source file or asset was deleted. Project format 9 and every asset identifier
(Image 11, Video 12, FrameSequence 13) are unchanged. All six engine profiles,
five studios, generators, rendering paths, physics and AMD acceleration code
are untouched apart from the shared-helper swaps listed below.

## 1. Reconciliation first

PR #92 was brought up to date with `claude-physics-development` before any new
work, so nothing from the other session is lost:

| Commit | What |
|---|---|
| `e05e5b4` | Other session's trial merge of PR #92 (883a7f0) into physics `d7223dc`; fast-forwarded |
| `9aab20c` | Merge of physics `76eec65` (platformer lifts and start points, SIM MAKE single-transaction placement and road lookup, `survival_stalker_sight_test`). One conflict, `windows-smoke.yml`: kept `mtb_all_tests`. `Core/dx12_runtime.hpp` restored (the other session had deleted it as unused; restored under the no-deletion rule, decision left to the owner) |

CI on `9aab20c`, all success: full regression 50178224276, smoke 50178227129 and
50178232480, Qt editor and installer 50178232417, Blueprint C++20 50178232433,
fast build 50178232537.

## 2. Commits on this branch

| Commit | Change |
|---|---|
| `8d06030` | One FNV-1a: `Core/mtb_fnv1a.hpp` replaces 12 hand-written copies (audio importer, clone media importer, four FPS checkpoint codecs, hybrid engine, voice asset store, dialogue voice, recording I/O, MP4 timeline, PNG import in `main.cpp`). Outputs byte-identical; `main.cpp` keeps its decimal text form for existing catalogs. The 64 KiB hashing buffer in `hybrid_engine.hpp` moved to the heap. New `mtb_fnv1a_test` |
| `b25bc14` | One CRC-32: `Core/mtb_crc32.hpp` (table built at compile time) replaces the bitwise loop in `stage_zip.hpp` and the private table in `Editor/zip_writer.cpp`. Read buffers in `stage_zip.hpp`, `clone_media_asset_importer.hpp` and `AppShell/recording_io.hpp` moved to the heap. `(std::min)`/`(std::max)` in `windows_wasapi_backend.hpp` and `main.cpp`. New `mtb_crc32_test` |
| `451927f` | Source Quality System 1.0.0-claude-verified: nine sections, shared foundation, umbrella header, CLI, CMake wiring with runtime-isolation guard, tests |
| `a45891a` | Two rule refinements found while auditing the real tree (documented include-guard waiver; self-overlapping repeat patterns graded Advisory) |
| `2070a5a` | This record, the audit report and the BUILD_CHECKLIST entry |
| `d2c9f8a` | `benchmarks/run_benchmarks.sh`: rebuilds the three before/after baselines from Git (`ac29402`, as the performance notes specify) and runs all three benchmarks; the audit now counts those headers as generated |
| `5e3f0bd` | Voice pipeline moved to `mtb::audio::voice_pipeline`; new `voice_speech_api_coexistence_test` |
| `c6ec013` | FFmpeg provider: temp-file leak fixed, launch code shared; new `clone_ffmpeg_process_test` with a stand-in FFmpeg |
| `60c5c11` | `PhysicsProvider` enum moved to `stage_physics_provider.hpp`; the engine registry no longer includes the physics bridge. Files recompiled per edit: `stage_physics_bridge.hpp` 109 → 57, `stage_objects.hpp` 116 → 66, `scene2d.hpp` 138 → 96. Clean-build CPU 449.6 → 443.7 s (noise level) |
| `1bc48be` | Isolation test fix: smoke run 50185112631 marked it "Not Run" because CTest treats `$<TARGET_FILE:>` as a build dependency; it now passes plain paths and reports Skipped in tests-only builds |

## 3. The system

`WindowsNext/tools/source_quality/` — see its README. One shared foundation
(`mtb_audit_common.hpp`: lexer, scope tracking, saturating counters, checked
arithmetic, bounded findings, cancellation, report types) used by every section;
hashing reuses the engine's `mtb_fnv1a.hpp`. Sections: duplicates, source rules,
includes, include graph, dead code (advisory only), symbol conflicts, duplicate
assets, Ninja build performance, dashboard. Read only: it never edits, moves or
deletes a file.

### Defects in my own first draft, found by running it on the real tree

| Problem | Fix |
|---|---|
| `struct Outer::Inner {` was recorded as a second definition of `Outer` (false conflict on `NativeViewport`) | Qualified names kept |
| A file opening with `#ifndef _WIN32` was taken for an include guard, hiding a platform alternative | A guard needs the matching `#define` next |
| A Windows type and its non-Windows stub (`CpuMonitor`) were reported as a conflict | Definitions behind `#if` are reported as platform alternatives |
| `CHECK` macros of separate test programs were compared with each other | Test and tool folders are separate programs |
| Includes reaching `../../../integrations/` (outside `WindowsNext`) reported missing | Resolved on disk, counted as outside the scan root |
| A header generated by the build (`native_blueprint_generated.inc`) reported missing | Info when a build script names it |
| 810 duplicate and 103 style findings in vendored `dr_flac.h` | Vendored folders are scanned for includes only |
| `near`/`far` locals in standalone tests flagged as Windows macro clashes | Only code that can meet `<windows.h>` |

## 4. Verification

| Check | Result |
|---|---|
| Every header compiled alone, GCC 14, `-std=c++20 -Wall -Wextra -Wpedantic -Wconversion -Wshadow -Werror` | pass |
| Tests, GCC, ASan + UBSan, `-Werror` | 10/10 sections pass |
| Tests, GCC `-O2 -DNDEBUG` (no `assert` reliance) | pass |
| Tests, clang `-O2 -Werror` (with `-Wsign-conversion` via `-Wconversion`) | pass |
| Linux full build and CTest | 249/251; the 2 failures are the Windows-only `hybrid_asset_pipeline_test` (not built on Linux) and `hybrid_project_files_test`, same as the base |
| MinGW-w64 Windows cross build, all targets | compiles; app link needs `-municode` under MinGW only (MSVC unaffected) |
| Affected Windows tests under Wine (CRC, FNV, stage ZIP, importers, checkpoints, voice store, all quality-system tests) | 33/33 pass |
| Full Windows suite under Wine | 8 failures, all in code this branch does not touch and all Wine limits (Media Foundation, file locking, speech, video, system info). `hybrid_asset_pipeline_test` exits 54 identically at base `9aab20c` |
| Runtime isolation, real app binary (`MTBStudioX Pro.exe`, 6,212,168 bytes) | no tool code; positive control: `mtb_source_audit.exe` contains the marker |
| Configure guard, negative test (app given the tool include folder) | configure stops with the intended error |
| `tools/check_test_registration.py` | 332 test files, all registered |

### GitHub Actions (Windows, MSVC)

| Run | Workflow | Commit | Result |
|---|---|---|---|
| 50209351046 / 50209353113 | Full regression / smoke | `60c5c11` | success, 350/350 and 256/256; Qt editor, Blueprint, fast build also success |
| 50197104006 | Full regression | `c6ec013` | success, **350/350**, including `clone_ffmpeg_process_test` (real Windows launch path) and `voice_speech_api_coexistence_test` |
| 50197093502 | Smoke | `c6ec013` | success, 256/256 |
| 50197107570 / 50197111022 / 50197114312 | Qt editor + installer / Blueprint C++20 / fast build | `c6ec013` | success |
| 50187112156 | Full regression | `1bc48be` | success, 348/348; isolation test Passed against the MSVC-built app; engine audit 2.1 s |
| 50187108705 | Smoke | `1bc48be` | success, 255/255; isolation test Skipped (app not built in smoke) |
| 50189486636 | Qt editor, installer, portable | `1bc48be` | success (includes the `zip_writer.cpp` CRC change) |
| 50189490306 | Fast build and app self-test | `1bc48be` | success |
| 50184538475 | Blueprint C++20, GCC strict and sanitizers | `451927f` | success |
| 50184530198 | Full regression | `451927f` | success, 348/348 |
| 50185112631 | Smoke | `2070a5a` | failure: isolation test "Not Run"; fixed in `1bc48be` |

Tests include forced hash collisions (code windows and assets), findings-limit
truncation, cancellation, deterministic output across runs, HTML escaping and
CSV formula-injection neutralisation.

## 5. Benchmarks (2-core Linux container, best of runs)

| Workload | Before | After |
|---|---:|---:|
| Stage packing, 84 MB stage, 240 files (`write_stage_zip`) | 954 ms | 316 ms (3.0×), byte-identical ZIP, every CRC verified by Python `zipfile` |
| Full engine audit, 754 files / 4.2 MB | — | 2.7 s wall, 125 MiB peak; identical findings on repeat runs |

## 6. Audit of the engine and what was done with each finding

Final report (commit `a45891a`): 3 errors, 19 warnings, 438 advisory, 48 info.
Full report: `docs/source_quality_report_20261218/` (`report.md`, `report.json`).

| Finding | Decision |
|---|---|
| 12 FNV-1a copies | **Repaired** (`8d06030`) |
| 2 CRC-32 copies, one bitwise | **Repaired** (`b25bc14`), 3× faster packing |
| 64 KiB / 32 KiB stack buffers in worker-thread code (stage ZIP, clone media importer, recording hash, hybrid engine hash) | **Repaired**: heap |
| `std::min(`/`std::max(` after `<windows.h>` | **Repaired**: parenthesised |
| 3 benchmark files include baseline headers that exist nowhere | **Resolved** (`d2c9f8a`). By design: the baselines are the pre-optimisation headers taken from Git. `run_benchmarks.sh` now does that. All three run with matching results: frame history 8.08× / 2.45× / 3.55×, asset browser 13.75× / 5.21× / 3.37× / 1.65×, CPU upscale 1.57–1.64× |
| `mtb::audio::SpeechProviderKind` and `SpeechRequest` defined differently in `speech_generation_service.hpp` (app) and `voice_speech_provider.hpp` (voice queue/cache, used only by its tests so far) | **Repaired** (`5e3f0bd`): the pipeline's three headers moved to `mtb::audio::voice_pipeline`; both APIs kept, no behaviour change. Including both failed on `9aab20c` ("multiple definition of enum class mtb::audio::SpeechProviderKind"); the new coexistence test does exactly that. Pipeline tests pass under ASan/UBSan and ThreadSanitizer. Note for Codex: the unmerged `codex/voice-provider-handover` branch (2026-12-15) has older copies of these headers |
| 14 × 64 KiB `wchar_t` path buffers in `main.cpp` | **Reviewed, kept**: Open/Save dialog paths, one per UI handler on the main thread (1 MiB stack), never nested |
| `clone_ffmpeg_video_provider.hpp`: ~35 lines of launch code repeated | **Repaired** (`c6ec013`), and a **bug found** while testing it: the job folder was removed while the output file was still open, so on Windows every successful conversion left its re-encoded video in `%TEMP%\MTBStudioX_FFmpeg`. Shared `JobFolder` / `run()` / `read_file()` close every stream before removal. New `clone_ffmpeg_process_test` runs the real launch path against a stand-in FFmpeg (success, failures, oversize, bad JPEG, budget, timeout kill, no leftovers): fails on the old code, passes on the new |
| 4 headers nothing includes: `clone_project_analyzer.hpp`, `dx12_runtime.hpp`, `libvlc_playback_provider.hpp`, `windows_video_frame_extraction.hpp` | **Kept** (no automatic deletion). Owner to decide |
| 104 possibly unused functions | Advisory list only |
| `main.cpp` parses 943 KiB of project headers from 230 files; headers with wide rebuild impact | Engine registry decoupled from the physics bridge (`60c5c11`). Other wide headers are genuinely used by their includers (checked: catalog → importer path check; waveform → mixer is one small struct, not worth a split). Splitting `main.cpp` is a larger refactor, not done |
| Physics test scaffolding repeated in three tests | Test code, kept |

## 7. Remaining blockers

1. Owner decision on the four unreferenced headers (kept).
2. Hardware checks that need a real Windows PC: play-window resizing, DX12
   presentation, AMD NPU and FFmpeg paths. CI covers compilation, tests and the
   installer; it has no GPU or NPU.
3. PR #92 is still a draft; it has not been merged into `codex/windows-integrated`
   (waiting for the owner's go-ahead).
