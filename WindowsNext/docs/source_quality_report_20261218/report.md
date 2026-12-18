# Source quality report

MTBStudioX Source Quality System 1.0.0-claude-verified, commit `a45891adf8467fd12838c331dbee5f347b73d576`, 2026-12-17T23:38:55Z.
754 files, 4255 KiB, 2968 ms.

| Section | Status | Findings | Errors | Warnings | Time |
|---|---|---:|---:|---:|---:|
| source | complete | 16 | 0 | 15 | 70 ms |
| includes | complete | 4 | 3 | 0 | 0 ms |
| graph | complete | 30 | 0 | 0 | 0 ms |
| dead_code | complete (advisory: no compiler-backed whole-program evidence) | 108 | 0 | 0 | 41 ms |
| build | partial (some tasks have no time in .ninja_log (not built yet or up to date)) | 16 | 0 | 0 | 8 ms |
| duplicates | complete | 333 | 0 | 4 | 2802 ms |
| symbols | complete | 3 | 0 | 2 | 44 ms |
| assets | complete | 0 | 0 | 0 | 1 ms |

| Module | Files | Tested | Errors | Warnings | Health |
|---|---:|---:|---:|---:|---|
| AppShell | 40 | 26 | 0 | 14 | review |
| Editor | 33 | 0 | 0 | 0 | unknown |
| Shaders | 1 | 0 | 0 | 0 | unknown |
| ThirdParty | 1 | 0 | 0 | 0 | unknown |
| asset | 1 | 1 | 0 | 0 | good |
| audio | 11 | 8 | 0 | 0 | good |
| backend | 1 | 1 | 0 | 0 | good |
| background | 1 | 1 | 0 | 0 | good |
| blueprint | 11 | 11 | 0 | 0 | good |
| blueprint_graph | 3 | 3 | 0 | 0 | good |
| button | 1 | 1 | 0 | 0 | good |
| capabilities | 1 | 1 | 0 | 0 | good |
| character | 5 | 4 | 0 | 0 | good |
| clone | 30 | 25 | 0 | 1 | review |
| controller | 1 | 1 | 0 | 0 | good |
| cpp20 | 1 | 0 | 0 | 0 | unknown |
| cpu | 2 | 2 | 0 | 0 | good |
| dialogue | 4 | 4 | 0 | 0 | good |
| dx12 | 19 | 12 | 0 | 0 | good |
| engine | 1 | 1 | 0 | 0 | good |
| fighting | 21 | 21 | 0 | 0 | good |
| fps | 21 | 18 | 0 | 0 | good |
| frame | 1 | 1 | 0 | 0 | good |
| gamepad | 1 | 1 | 0 | 0 | good |
| generated | 1 | 1 | 0 | 0 | good |
| hardware | 4 | 4 | 0 | 0 | good |
| hybrid | 6 | 6 | 0 | 0 | good |
| image | 3 | 3 | 0 | 0 | good |
| input | 2 | 2 | 0 | 0 | good |
| kokoro | 4 | 4 | 0 | 0 | good |
| libvlc | 1 | 0 | 0 | 0 | unknown |
| lsr | 3 | 3 | 0 | 0 | good |
| media | 2 | 2 | 0 | 0 | good |
| media_timeline | 19 | 19 | 0 | 0 | good |
| mp4 | 1 | 0 | 0 | 0 | unknown |
| mtb | 21 | 14 | 0 | 0 | good |
| npu | 1 | 1 | 0 | 0 | good |
| parallax | 2 | 2 | 0 | 0 | good |
| path | 1 | 1 | 0 | 0 | good |
| persistence | 1 | 1 | 0 | 0 | good |
| platformer | 4 | 4 | 0 | 0 | good |
| play | 1 | 1 | 0 | 0 | good |
| processing | 1 | 1 | 0 | 0 | good |
| project | 6 | 3 | 0 | 0 | good |
| rgba | 1 | 0 | 0 | 0 | unknown |
| scene2d | 1 | 1 | 0 | 0 | good |
| sdl | 2 | 1 | 0 | 0 | good |
| settings | 1 | 0 | 0 | 0 | unknown |
| sim_make | 6 | 6 | 0 | 0 | good |
| soundtrack | 1 | 1 | 0 | 0 | good |
| speech | 1 | 1 | 0 | 2 | review |
| sprite | 10 | 10 | 0 | 0 | good |
| stage | 18 | 18 | 0 | 0 | good |
| stage_play | 1 | 1 | 0 | 0 | good |
| survival | 11 | 10 | 0 | 0 | good |
| system | 1 | 1 | 0 | 0 | good |
| transport | 3 | 3 | 0 | 0 | good |
| upscale | 2 | 2 | 0 | 0 | good |
| utf8 | 2 | 2 | 0 | 0 | good |
| video | 2 | 2 | 0 | 0 | good |
| video_scene | 9 | 9 | 0 | 0 | good |
| voice | 16 | 14 | 0 | 0 | good |
| wav | 2 | 2 | 0 | 0 | good |
| windows | 11 | 6 | 0 | 0 | good |
