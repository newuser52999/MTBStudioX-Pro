# The four unreferenced headers — reconciliation record, 18 Dec 2026

Owner decision pending (issue #14). **None of these files is deleted, moved or
wired into the app by this record.** Since `bb1ec4d` the new
`unreferenced_headers_compile_test` compiles all four on every Windows run, so
they cannot break unnoticed while the decision is open.

Blobs are at branch `claude-repairs/msvc-warnings-and-header-checks-20261218`
(stacked on PR #95).

| Header | Blob | What it is | What the app uses instead today | Suggested decision for the owner |
|---|---|---|---|---|
| `Source/Core/clone_project_analyzer.hpp` (137 lines) | `3d40753` | One-call Clone Mode analysis: import plan → permission audit → licence audit → component catalog → `mark_analysed`. Read only. | Nothing calls the permission guard, licence audit or component catalog from the app. They are only used by their own tests. | **Keep and wire later.** It is the natural entry point when Clone Mode analysis gets a window. Not a duplicate. |
| `Source/Core/dx12_runtime.hpp` (35 lines) | `66cd59e` | Minimal DX12 device + queue that registers as the DirectX 12 graphics backend. | The app's DX12 work goes through `dx12_device.hpp` / `dx12_fence.hpp` and `hybrid_engine.start_graphics()`. | **Superseded; keep as reference.** It overlaps `dx12_device.hpp`. Removed as unused in `5680a8e`, restored in `9aab20c` under the no-deletion rule. |
| `Source/Core/windows_video_frame_extraction.hpp` (56 lines) | `31e3f13` | Opens one file with `WindowsVideoReader` and feeds `extract_video_frame_sequence` (COM + Media Foundation lifetime scoped). | No app file includes it. `extract_video_frame_sequence` itself is used by `video_scene_analysis_pipeline.hpp` and its tests. | **Keep and wire later** for a worker-thread "extract frames to FrameSequence (asset 13)" action. Not a duplicate. |
| `Source/Core/libvlc_playback_provider.hpp` (51 lines) | `9ad35d2` | Optional libVLC `PlaybackProvider` for general media, behind `MTB_ENABLE_LIBVLC`. | `MTB_ENABLE_LIBVLC` (OFF by default) links libVLC into the app but nothing includes this header, so turning it on adds a dependency and no provider. | **Owner call:** either wire it into `media_playback_router` when the option is on, or leave the option off. Licence notices are needed before shipping libVLC. |

Copyright © 2026 MTBSTUDIOX. All rights reserved.
