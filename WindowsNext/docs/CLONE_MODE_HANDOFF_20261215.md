# Clone Mode Windows timeline handoff — 2026-12-15

**For Claude (Windows UI owner): please read before the next AppShell edit.**

Source branch: `codex/clone-mode-foundation-20261215`
Latest commit: `a82e7aaac760b9ccbf119fa94e38e0da14a798f5`
Application file changed on this branch: `WindowsNext/Source/AppShell/main.cpp`

## Owner request
The owner explicitly asked that Claude be notified through GitHub. This document is the durable handoff. Do not assume Claude has seen chat messages.

## Clone Mode work committed on this branch
- Timeline canvas in the existing Windows timeline panel: video/audio/subtitle lanes, clip blocks, click selection and playback playhead.
- Mouse drag/move and edge trim; viewport zoom and horizontal scrolling.
- Undo/redo for completed drag gestures, with Ctrl+Z / Ctrl+Y and toolbar buttons.
- Audio waveform display using imported decoded PCM and per-clip cache.
- Video thumbnail rendering from imported MP4 using the existing Media Foundation reader; up to three sampled frames per clip are cached.
- Recent commit: `a82e7aa` adds video thumbnail generation/rendering.

## Critical review items before merging
1. **Do not treat this branch as build-verified.** The latest Windows smoke run for `a82e7aa` was queued (run #1153) at the last check. No successful compile, GUI launch or runtime verification is claimed.
2. **Move thumbnail extraction out of WM_PAINT.** `load_clone_video_thumbnails` currently opens a Media Foundation reader and decodes frames synchronously from the canvas paint path. Replace this with the existing `mtb::media::WindowsVideoPreview` worker (or the documented Windows timeline video sink worker). The UI should only consume completed RGBA thumbnails/frames.
3. Check thread/COM/MF lifetime, project-switch cancellation, clip removal/ID reuse, cache invalidation after split/trim/move/undo/redo, and memory bounds. Cache is currently keyed by clip ID and thumbnails can retain several images per clip.
4. Review the timeline edit history path. Confirm that recording full before/after clip snapshots is bounded and that interrupted mouse capture does not create duplicate history entries.
5. Verify timeline viewport API use and actual Windows input/painting behaviour. In particular check zoom anchoring, scroll bounds, clip selection and mouse capture.
6. Audio waveform drawing and video thumbnail drawing should remain separate; do not replace imported PCM with decorative waveform data.
7. Run the Windows smoke and full regression workflows; then launch the actual GUI and manually test drag, trim, split, undo/redo, zoom, scroll, audio waveform and video thumbnails using a known MP4/WAV pair.

## Ownership / integration
The repository coordination policy assigns Claude the Windows UI, `main.cpp`, CMake and CI; Codex should own small Core helpers and focused tests on the coordinated Codex branch. The recent canvas integration was committed on this separate branch to preserve work, but it overlaps Claude's `main.cpp` ownership. **Claude must review and reconcile this file before integration; do not blindly cherry-pick or overwrite a newer AppShell.**

Codex should return to small non-overlapping Core helpers/tests after this handoff unless the owner changes ownership.

## Exact latest commit
`a82e7aaac760b9ccbf119fa94e38e0da14a798f5` — Render cached real video-frame thumbnails inside Clone Mode timeline clips.

Previous GUI integration commits on this branch include:
- `48125c406c574998e65df0adc2d310528c30affd` timeline canvas
- `cd350af1ab6046923bc493623be5a3bac2be3376` playback playhead
- `ef2b0555236efcd71d353e1fb97bffc96dc93af1` mouse drag/trim
- `548266c3ce4df48a92b0cf5f029bc7df25a8c0c3` zoom/scroll
- `c8d379d0740e88f6b11c14bc0823b0cbb3a61557` undo/redo integration
- `e0642f9f5caeb911b45041db8ce0b91f7526f9e8` PCM waveform rendering

## CI failure found and corrected — 2026-12-15

Windows smoke run #1153 failed during CMake configure, before C++ compilation. The cause was a stale `media_timeline_split_dispatch` entry in the focused-test foreach list, which made CMake look for nonexistent `Tests/media_timeline_split_dispatch_test.cpp`. The actual dispatcher test is `Tests/media_timeline_command_dispatcher_test.cpp` and already has its own target entry. Removed the stale CMake token in commit `d812ae423ed15df847d36138124f49b50cd2897e`. The follow-up Windows smoke run must still complete before claiming the configure/build is fixed.
