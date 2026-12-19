# Kept dialogue voices now play back (18 December 2026)

Branch `claude-voice/kept-dialogue-playback-20261218`, stacked on pull
request 94 (FPS). `main` is unchanged. Nothing was deleted. Project format
stays at version 9.

## The gap

"Speak selected line" already saved each spoken take into the project folder
and linked it to its dialogue line (`DialogueCue::voice_asset_id`). Nothing
ever played that kept file again:
- Every Speak press synthesised the line afresh.
- Timeline playback was silent for dialogue.

Core already had the pieces, but the app did not use them:
- `project_wav_dialogue_audio_source.hpp` loads a kept WAV safely: it must be inside the project folder, recorded as Imported, the right engine, and size-limited.
- `dialogue_playback_controller.hpp` starts a line once when the playhead enters it and stops it when the playhead leaves.

## What changed

| Area | Change |
| --- | --- |
| Timeline (`AppShell/timeline_audio.hpp`) | `update_dialogue()` drives Core's `DialoguePlaybackController` with the project WAV source. Lines with a kept voice play on the mixer's Voice bus while the playhead is inside them. Pause, stop, a device change and a project reset silence them. An unsaved project (no folder) plays none. |
| Loading cache | New `KeptDialogueVoices` sits in front of the WAV source. Each take loads once, keyed by asset ID and content hash, so a reused ID or a replaced file loads afresh. A missing or damaged file is remembered instead of re-read on every 15 ms tick, and is retried after the next pause. The failure shows as "Some timeline audio could not be played." |
| App (`main.cpp`) | The timeline tick calls `update_dialogue()` with the saved project's folder. New **Play kept voice** button (control 315) plays the selected line's kept take on the same mixer path. It explains each case: no kept voice yet, project not saved, file could not be loaded, or no sound device running. The voice list and Speak button were narrowed to make room. |
| Window self-test | New step after "save the project": Speak line 1 (now kept in the project folder), press Play kept voice, check that it reports playing and the mixer handle is live, stop it, then save again to the same file. Skipped, with a note, when Windows has no voices. |
| Core | `dialogue_playback_controller.hpp` now includes `<cmath>`; it used `std::isfinite` without it. |
| Build | `timeline_audio_test` now links `audio_optional_codec_decoder.cpp`, as the other tests that load project audio do. |

## Tests

`timeline_audio_test` has a new `kept_dialogue_voices()` that writes a real WAV into a temporary project folder and checks:
- a stopped clock plays nothing
- playing inside the line sounds it (non-zero mixer output), and leaving the line stops it
- a missing kept file is reported, and is not loaded again until a pause
- a line with no kept voice is silent and not an error
- seeking back replays the line
- pause and `stop()` silence it
- an unsaved project plays nothing
- another engine's voice is refused
- `reset()` drops everything

| Check | Result here |
| --- | --- |
| `timeline_audio_test` | GCC 13 with ASan/UBSan: pass |
| `window_self_test_test` (new step in order) | pass |
| `project_wav_dialogue_audio_source`, `voice_line_player`, `dialogue_voice`, `dialogue_track` | pass |
| App shell | MinGW-w64 compile: no errors |

## Windows CI (MSVC), commit `79f4a19`

| Workflow | Run | Result |
| --- | --- | --- |
| Full regression | 50263056792 | **351/351**, `timeline_audio_test` passed. Window self-test in the real app: "Spoke line 1 (2.4 s). Kept in the project as voice asset 1", then "Playing kept voice 1 for line 1 (2.4 s); no sound device is running, so it is silent." The new step and all other steps passed |
| Smoke | 50263020487 | 257/257 |
| Qt editor | 50263060336 | success |
| Fast build | 50263064131 | success |

The CI runner has no sound device, which the app reported. Hearing the line is
a hands-on check.

Later Windows CI results are recorded in issue 14.

## Not done yet

- A line entered part-way through (a seek into its middle) plays its voice from the start. The mixer has `play_from`, but the Core controller does not pass an offset.
- The second voice stack (`voice_pipeline` namespace: registry, queue, cache, sequence, document codec) is still not used by the app. It duplicates this path, so the owner decides whether to keep it.
- Kokoro takes are not kept on dialogue lines yet; only Windows voices are.
- Character voice assignment (`character_voice_assignment.hpp`) is not in the app yet.
- Hands-on: press Play on a timeline whose dialogue lines have kept voices and listen.
