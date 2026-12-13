# Windows build checklist

## Claude — Windows application

- [x] First connect stage editor state to project saving and loading. Verify layer positions, visibility, camera and zoom after reopening a project and after recovery.
  Done on `claude-physics-development` (`ea2ca93`). `stage_editor_document_test` reopens a project, recovers an autosave and moves the project folder. Not yet tried by hand on Windows.
- [x] Connect the basic physics provider to playable stage mode. Test landing, jumping through platforms from below and wall collision.
  Done (`ebd6071`, `c76e270`). A Play test level button opens it, and a project with stage objects plays its own stage. `stage_play_test` runs both levels end to end.
- [x] Connect the timeline audio preview below to main.cpp. Check play, pause, seek, project replacement and output device changes on Windows.
  Done (`3a908d3`, `35b1555`). Buttons add the selected asset to the timeline and remove the last clip. `timeline_audio_test` covers play, pause, seek, device changes and project replacement. The Windows hardware pass is still outstanding.
- [ ] Present decoded video frames in the viewport and verify seeking and audio alignment with a known media sample.
  The viewport side is done (`7b803b6`): `Source/AppShell/timeline_viewport.hpp` shows timeline pictures, and still clips play today. **Waiting on the decoder adapter** to implement `TimelineMediaSource`'s `open_video`, `seek_video`, `video_frame` and `close_video`; nothing else in the application needs to change. `drift_ms()` reports timeline time minus the shown frame's time for the alignment check.

## Codex — modules and verification

- [x] Integrate the stage physics changes through 068c716 and run the focused physics test.
- [x] Add a timeline audio preview owner and tests in the existing mixer sink target.
- [ ] Supply the video decoder adapter and tests separately from viewport work.
- [ ] Check project recovery and asset validation against the integrated stage changes.
- [ ] Verify the release candidate with Windows smoke, full regression and GUI launch checks. Record manual hardware results separately.

## Timeline audio interface for Claude

Include WindowsNext/Source/Core/media_timeline_audio_preview.hpp. Construct one mtb::audio::MediaTimelineAudioPreview with hybrid_engine.audio_mixer(). The mixer must outlive the preview. Use the same thread as mixer operations.

Load validated, decoded mono or stereo clips with add_asset(asset_id, std::move(decoded)). Each ID is unique per project. Call update(session.media_playback()) after each transport action and clock advance, before audio rendering. A false result means at least one clip could not start or seek. Report that failure. Call stop() before device changes and reset() before replacing the project or its audio buffers. Destroy the preview before the mixer. This helper handles audio only.
