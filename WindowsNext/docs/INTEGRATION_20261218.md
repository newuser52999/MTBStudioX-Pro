# Integration record, 18 December 2026

Branch `claude-integration/phase3-blueprint-20261218`, pull request 92 into
`codex/windows-integrated`. `main` and every earlier branch are unchanged.

## What is in it
79 of the 84 other open pull requests. Left out on purpose:
- 16: superseded by 36
- 19: the same fix as 30, which also covers a refused reset
- 37 and 39: archives and build evidence, no product code
- 80: the alternative to 77. Issue 14 says not to wire both.

## Defects fixed while integrating
| Area | Defect | Fix |
| --- | --- | --- |
| Project files | Three different version 8 layouts; asset kind 11 was Video in one and Image in another | Version 9; all three still load |
| Timeline | Phase 3 refused the app's own MP4 and PNG imports | Older asset kinds accepted for clips |
| App window | Clone timeline buttons reused the stage editor's IDs 260-265 and 296, sat on Split and Trim, and did not compile | IDs 541-547, own space, compiles |
| App window | Unreadable clips were decoded again on every repaint | Remembered as empty |
| Clone Mode | Publishing to a new subfolder always failed | A missing folder is no longer treated as a link |
| Clone Mode | No job could finish: the pipeline registered no processor | The local step it performs is registered |
| Asset import | Pull request 29 stored a project generation but never compared it | Compared; each project gets its own |
| Survival Horror | Time scale applied twice, so 2x ran at 4x | Applied once |
| Kokoro | A job started with no program chosen | Refused |
| Sources | Literal `\n` text in seven files broke code or hid headers | Corrected |
| Tests | 84 test files were never registered | Registered; `mtb_all_tests` builds whatever CTest lists |

## Not connected to the app yet
These are built and tested as modules only. Nothing in the app or editor calls them.
- FPS Engine: now registered with a playable test level (see
  `FPS_PLAY_LEVEL_20261218.md`). Still not connected: split-screen, campaign
  checkpoints and the third-person camera.
- AMD HIP compute and physics, UMA budget, quality governor, LSR provider
- ONNX Runtime and Ryzen AI provider chain
- Codex Blueprint runtime (scheduler, events, registry). The app and editor use
  `blueprint_executor.hpp`. One of the two should become the only runtime.
- Voice Generator pipeline foundations: kept dialogue voices now play on the
  timeline and from a Play kept voice button (see `VOICE_PLAYBACK_20261218.md`).
  Still not connected: the `voice_pipeline` stack, character voice assignment
  and keeping Kokoro takes on lines.

## Not possible without the target PC or new work
- Real NPU, HIP and FSR runs. Set `MTB_ONNXRUNTIME_ROOT` to build the ONNX
  provider; there is no Vitis AI session code yet.
- Racing has no engine in Core; the editor lists it as planned.
- Hands-on checks in `HARDWARE_CHECKS.md`.
