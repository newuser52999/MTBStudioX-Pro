# Parallel development coordination

Only Claude and Codex are active. The owner assigned large files to Claude. This replaces the earlier PC and phone split. Preserve all earlier contributions.

| Owner | Branch | Scope |
| --- | --- | --- |
| Claude | `claude-physics-development` | Windows UI, main.cpp, large engine files, architecture, stage editor, physics, gameplay, CMake and CI configuration |
| Codex | `codex/windows-integrated` | Small audio, video, timeline and persistence helpers, focused tests, integration branch and running existing Windows checks |

Fetch origin and read this file and [the checklist](BUILD_CHECKLIST.md) on origin/codex/windows-integrated before starting. Check main, the assigned branch and the other branch for changes. Inspect work/four-engine-completion before editing overlapping modules. Keep edits on your branch. Record files, tests run, blockers and requested handoffs in branch notes or the PR. Confirm any ownership change before overlapping edits. Never assume another session has read a note.

Preserve newer work. Use reviewed PRs and build checks. No force pushes, direct changes to main or merges to main without owner approval. Scheduled tasks follow the same rules.

## Current file handoff

The application steps in WindowsNext/docs/CLAUDE_STAGE_HANDOFF.md are for Claude under the owner's updated split. Codex integrated the stage data changes through d0650b0 and is checking asset recovery in hybrid_asset_pipeline_test.cpp and implementing a separate video adapter in small Core headers and media_timeline_video_sync_test.cpp. Claude keeps main.cpp, CMake and CI. Check these notes on origin/codex/windows-integrated even if your own branch still has the older PC/phone assignments.

## Phone Claude — claude-phone/* branches (added 2026-12-13)
Owns CI speed and build-time fixes in `.github/workflows/` only, on its own `claude-phone/...` branches, delivered by pull request into `claude-physics-development`. Does not edit `WindowsNext/` source, CMake files or the Codex branch. The PC Claude session keeps `claude-physics-development`; Codex keeps `codex/windows-integrated`.

## Unwired modules (added 2026-12-14)
Before deleting or rewriting a header the app does not use, check
[WindowsNext/docs/MODULE_STATUS.md](WindowsNext/docs/MODULE_STATUS.md). It
records which are superseded, which wait for a feature, and who owns them.
Gemini, if active, works on its own branch (`gemini-development`) and should
agree a scope here before editing files listed for Claude or Codex.

## Role split proposed by the owner (2026-12-14)

The owner proposed this split; Claude confirmed its branch the same day.
ChatGPT (Codex) confirms on its own branch. Until then, the table above stays
in force for anything not listed here.

| Owner | Branch | Scope |
| --- | --- | --- |
| ChatGPT (Codex) | `codex/windows-integrated` (or another `codex/*` branch) | Core module integration, generators, physics providers, asset management, runtime services, focused regression tests, module fixes and patches |
| Claude | `claude-physics-development` | Windows compilation, application shell (`main.cpp`, AppShell windows), CMake integration, full regression testing, executable packaging, Hugging Face publishing, Windows build repairs |
| Gemini | `gemini-development` | To be agreed here before editing files listed above |

Hand-offs and rules under this split:

- Physics providers move to ChatGPT. Claude's latest physics work stays as it
  is: survival motion on the MTBX bridge (`survival_bridge_motion.hpp`,
  59927e5) and fighting knockback (`fighting_knockback.hpp`, `place()` in
  `fighting_physics_runtime.hpp`, 9a9cb67), both with tests. Further changes to
  those Core headers are ChatGPT's; Claude only changes how `main.cpp` calls them.
- New Core modules and tests from ChatGPT need two things from Claude: CMake
  registration (the `foreach(test_name ...)` list and the
  `windows-smoke.yml` target list) and any application wiring. Record those
  requests under "Next handoff" in BUILD_CHECKLIST.md with the file names and
  the function to call.
- Nobody commits to `main` or merges into it without the owner's approval.
  Read `main` and `module-integration` freely, but commit on your own branch.
- Verified Windows builds reach Hugging Face only through the full-regression
  workflow's `publish-huggingface` job, each in its own
  `builds/<branch>/v<version>-<sha>/` folder. The owner's
  `huggingface-sync.yml` on `main` stays as it is.

## Voice Generator: free providers only (owner, 2026-12-14)
Use only free voice providers (Windows built-in voices, Kokoro, Piper). Do not
add paid or API-key services such as ElevenLabs, Azure or OpenAI. See
[WindowsNext/docs/VOICE_PROVIDERS.md](WindowsNext/docs/VOICE_PROVIDERS.md).

## Voice pipeline handoff — 2026-12-15

Codex inspected the owner-supplied voice generation service/pipeline code against this branch. The new pipeline's seven foundational headers and its two service/pipeline files are not yet present; the existing speech service uses a different encoded-WAV provider contract. Do not paste the pipeline into the current tree as-is. See [WindowsNext/docs/VOICE_PIPELINE_HANDOFF.md](WindowsNext/docs/VOICE_PIPELINE_HANDOFF.md) for the exact dependency inventory, API mismatch, C++20/CMake ownership handoff, integration sequence and verification requirements. Claude owns CMake/CI changes. Codex can implement the small foundational Core headers and focused tests on this branch once the new provider/audio-buffer contracts are established.

## Blueprint execution handoff — 2026-12-15

Codex verified the existing `blueprint_execution_hooks.hpp`, debugger/profiler headers, both focused test sources and the CMake registrations on this branch. The hooks adapter and tests already exist; `blueprint_execution_hooks_test` is registered once and requests C++20, while the application global standard remains C++17. The profiler API assumed by the hooks is present. Review hardening items and the Stage 1 executor integration request are recorded in [WindowsNext/docs/BLUEPRINT_EXECUTION_HANDOFF.md](WindowsNext/docs/BLUEPRINT_EXECUTION_HANDOFF.md). Claude owns the execution engine, UI, CMake and CI; do not duplicate the test target or claim end-to-end pause/step behavior until the executor honors the hooks. No build/test run is claimed by this handoff.

## Blueprint profiler hardening — 2026-12-15

Codex made a small Core reliability fix on `codex/windows-integrated`: `BlueprintProfiler::Scope` now has an explicitly `noexcept` destructor and catches instrumentation exceptions. Its focused regression test checks nothrow destruction/move construction and exactly-once recording after a move. The existing `blueprint_debugger_profiler_test` CMake target already covers this file; no duplicate target was added. See `WindowsNext/docs/BLUEPRINT_EXECUTION_HANDOFF.md` for commit SHAs and verification status. Files were fetched back after commit; no build or CTest run is claimed. Claude: please run the focused target/test on the coordinated build before treating it as passed.


## Voice asset persistence handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/voice_asset_store.hpp` and focused test source `WindowsNext/Tests/voice_asset_store_test.cpp`. The store writes generated immutable PCM as IEEE-float WAV under `Assets/Audio/Voice/voice_<id>.wav`, uses the existing atomic-file helper, refuses to overwrite an existing asset, and registers a shared `AssetKind::Audio` record only after the file is written. If catalog registration fails, it removes the newly written file. The test checks WAV round-trip decoding, catalog metadata, duplicate rejection, invalid-buffer rejection and (when the host permits symlink creation) rejection of an Assets-directory symlink escaping the project root.

**Claude handoff required:** register `voice_asset_store_test` in `WindowsNext/CMakeLists.txt` using the established test-target convention, run the focused test and Windows x64 smoke build, and report actual results. Claude owns CMake/CI under the current split; Codex has not changed CMake or claimed this new test has run. Source/test commits: `bf9139f192ad8c021522a2203e4c4af6720cfc21`, `27e1dc1ebd0651628a429ca1c1aaa6c464e28842`, `a74e66e7540e7acbaead892f4e1eef20ff52c432`, `411c393bdd2a4e4a71cf5e905ea95a709929a45b`, `2154b06e2823ab76155420f6bbab9412f3f24735`, `c656f3236f55f28dbb5dac4f684af6ff1c6b2d47`.


## Character voice assignment handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/character_voice_assignment.hpp` and `WindowsNext/Tests/character_voice_assignment_test.cpp`. The helper keeps character-to-voice relationships separate from the serialized character geometry model, stores character and voice asset IDs plus pitch/speed/volume settings, and validates both records against the shared AssetCatalog (imported Character and Audio assets, matching engine). It supports reassignment, shared voice assets, removal, and transactional load: malformed, truncated, duplicate or wrong-engine input leaves the existing assignment set unchanged. Float serialization uses max_digits10 to preserve settings accurately.

**Claude handoff required:** register `character_voice_assignment_test` in `WindowsNext/CMakeLists.txt`, run the focused target and Windows x64 smoke build, and report actual results. Claude owns CMake/CI. Codex has not executed the test or changed CMake. Commits: `47457632dd1826af0d80fb733935b819f6437589`, `47ca14cc8e52f38043453743506a8cee0dbde82a`, `4984f2d523d43b7c9c320e84934c955ae4dbc676`.


## Dialogue-to-character voice handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/dialogue_voice_binding.hpp` and `WindowsNext/Tests/dialogue_voice_binding_test.cpp`. The resolver looks up a speaker's character asset ID in `CharacterVoiceAssignments`, revalidates both Character and Audio records against the current AssetCatalog and engine, and returns the assigned voice asset ID plus pitch/speed/volume settings. `attach_dialogue_voice` applies the voice ID to an existing `DialogueCue` without changing its text, locale or timing; failed resolution leaves both cue and output binding unchanged.

**Claude handoff required:** register `dialogue_voice_binding_test` in `WindowsNext/CMakeLists.txt`, run the focused test and Windows x64 smoke build. Claude owns CMake/CI. Codex has not run this test or claimed end-to-end speech playback. Commits: `399694fb3610b8522b618c278f2dac3184e9f640`, `da246c58d6861929efe8cf0780f36fee66a1f0d1`.


## Audio mixer PCM ownership repair — 2026-12-15

Codex found a lifetime defect while connecting dialogue playback: `VoiceLinePlayer` retained a shared PCM buffer, but `AudioMixer` stored only an `AudioClipView` raw sample pointer. Clearing or rebinding the player while a clip was still active could leave the mixer with a dangling pointer. Fixed by adding `AudioMixer::play_owned`, retaining an immutable shared owner in the active mixer voice, releasing it on stop/completion/stop_all, and clearing stale ownership when a mixer slot is reused. `VoiceLinePlayer::speak` now uses this owned playback path whenever it has shared PCM. Extended `voice_line_player_test.cpp` to clear the player immediately after queueing playback, then verify the mixer can still render the samples and releases ownership after completion. Existing `voice_line_player_test` target is already in the focused CMake registration; no CMake edit was needed.

Commits: `e5bd060f0cd20e54c00629896f0adb46cb4bf3a8`, `50358aadb0a64991f2bb25d6447229eec8000759`, `371ef855b96da8ef3fd1a4b0f86c5c3d4d1ada97`, `718aa17f2fed5d5a88b0fa32355042cdc68ee453`. Files fetched back from GitHub and inspected. No workflow run was returned for the test commit; compile/CTest and Windows smoke execution are still unverified.


## Dialogue timeline scheduling handoff — 2026-12-15

Codex extended `WindowsNext/Source/Core/dialogue_playback_controller.hpp` with `DialogueAudioSource` and `DialoguePlaybackController`. The controller checks cue time windows, validates imported Audio assets against the selected engine, loads immutable PCM through the project-source adapter, and queues it on the Voice bus using mixer-owned PCM lifetime. Repeated updates inside one cue do not start duplicate voices; leaving the cue window stops the scheduled voice; seeking backwards clears schedule state and allows replay. It uses a fixed 256-slot schedule. Extended the existing `voice_line_player_test` source with timeline start/boundary, duplicate suppression, end stop, backward-seek replay and stop-all cases; existing target avoids a new CMake registration.

Commits: `6235cdf1a3996d2717ba50d6ef681c9ae56e5405`, `190f30b83353104d8a50dcaf68e818d2a5ae91f6`. Source and test fetched back and inspected. C++ compilation, CTest and Windows smoke build remain unverified; Claude owns CMake/CI.


## Project WAV dialogue loader handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/project_wav_dialogue_audio_source.hpp` and `WindowsNext/Tests/project_wav_dialogue_audio_source_test.cpp`. `ProjectWavDialogueAudioSource` implements the `DialogueAudioSource` adapter consumed by `DialoguePlaybackController`: it resolves an imported Audio asset by ID from the selected engine, requires a project-relative WAV path, canonicalizes the resolved file and rejects paths escaping the project root (including symlink escapes), enforces a configurable decoded-sample/file-size limit, decodes through the existing `AudioAssetImporter`, and returns a validated immutable shared `VoiceAudioBuffer`. The focused test creates a project WAV using `VoiceAssetStore`, checks exact PCM round-trip, rejects unknown/zero/wrong-engine IDs and verifies sample limits and symlink containment where symlink creation is permitted.

**Claude handoff required:** register `project_wav_dialogue_audio_source_test` in `WindowsNext/CMakeLists.txt` and run the focused test plus Windows x64 smoke build. Claude owns CMake/CI. Codex did not modify CMake and has not run compilation or CTest. Commits: `322c3c9d69df3f0dbea27c34acdce51ba0f6c999`, `0efa6d783068fa413610b308877179061d7edec3`, `8f18b3157d0dc9d6a312533c8ba41be6947761eb`.


## Generated dialogue voice workflow handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/dialogue_voice_generation_workflow.hpp` and `WindowsNext/Tests/dialogue_voice_generation_workflow_test.cpp`. The workflow validates the target imported Character asset and existing dialogue cue before invoking synthesis, delegates provider selection to the existing local-first `SpeechGenerationService`, persists generated audio through `VoiceAssetStore` and the shared `AssetCatalog`, assigns the resulting Audio asset to the character with supplied pitch/speed/volume parameters, then updates the cue's voice asset ID without changing cue text, locale or timing. If cue update fails after assignment, the previous assignment is restored (or the new assignment removed). The generated audio asset is intentionally retained as reusable project content if a later assignment/cue step fails; it is not silently deleted.

The focused test uses a deterministic local fake speech provider and checks generated WAV persistence, catalog registration, character assignment, cue binding, dialogue metadata preservation, parameter propagation, resolver compatibility, and early rejection of invalid character/duplicate asset requests.

**Claude handoff required:** register `dialogue_voice_generation_workflow_test` in `WindowsNext/CMakeLists.txt`, run the focused target and Windows x64 smoke build. Claude owns CMake/CI. Codex has not compiled or executed this test. Commits: `a866446cade7af73a95df97a17e67faf4fc78201`, `61570dd02932a1a0b0ad9bbb9a24e2aeea07e204`.


## Project video asset resolution handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/project_video_asset_resolver.hpp` and `WindowsNext/Tests/project_video_asset_resolver_test.cpp`. The resolver maps an imported AssetCatalog ID to a canonical project-local video file, validates selected engine, Background asset kind and Imported state, accepts only the Windows preview's supported common extensions (.mp4, .m4v, .mov, .wmv, .avi), enforces a configurable file-size ceiling (default 20 GiB), and rejects traversal, missing files and symlink escapes. `WindowsTimelineVideoSink` now has a constructor that accepts this resolver directly, removing the need for callers to write an ad-hoc ID-to-path lambda. It also advertises paused-preview support because its sink can seek/present without starting audio. Extended `media_timeline_video_sync_test.cpp` to verify the paused-preview contract.

**Claude handoff required:** register `project_video_asset_resolver_test` in `WindowsNext/CMakeLists.txt`; run the focused resolver and existing `media_timeline_video_sync_test` targets, then the Windows x64 smoke build. The Windows-specific sink path also needs its native Media Foundation test run on Windows. Claude owns CMake/CI. Codex has not run compilation or tests. Commits: `d4d6ec579ee8144859edca2e747d7e70f1af4db9`, `46b07fa29e2f6feb3c073b3c6f34ecc3ee4912a5`, `b389d8835c32167476e5351e6a0be877fc5c6616`, `a2672c7e1e8a8a94b2fe1501e12bcdd2ae264794`, `1caa37983f420535526132f4d9383c7bfa1ee64b`, `7a07acdb46a52f6a89c36397f82ebe9c77f8edc9`, `83edd73b18602b8205cded4397a7a55190086234`.


## Bounded video frame extraction handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/video_frame_sequence_extractor.hpp`, the Windows Media Foundation adapter `WindowsNext/Source/Core/windows_video_frame_extraction.hpp`, and `WindowsNext/Tests/video_frame_sequence_extractor_test.cpp`. The generic extractor samples deterministic timestamps across a finite video duration, validates RGBA dimensions/buffer size, and enforces configurable interval, frame-count, per-frame byte and total retained-byte limits. Decoder and output persistence are caller-provided callbacks; the extractor does not retain an unbounded frame collection. The Windows adapter opens a local absolute video path, reads actual duration, clamps requested extraction to that duration, and scopes COM/Media Foundation initialization around the operation.

The portable focused test covers successful timestamp sampling, frame-count and byte-budget limits, oversized frames, malformed RGBA buffers, decoder failure, output callback failure and invalid options.

**Claude handoff required:** register `video_frame_sequence_extractor_test` in `WindowsNext/CMakeLists.txt`, run it in the focused test suite, and compile the Windows-only adapter as part of the Windows x64 build. Verify a real local MP4 fixture through the adapter on Windows before marking native extraction passed. Codex has not compiled or executed these changes. Commits: `df2697ea3aa2113154fc9285e290dbda3371cea5`, `c111d9cbb50bc8751a7309dfdd64eeaa81200110`, `20db58e0bf4e3c5d72fd24d6de31e54736da0ea9`, `1ede42d7d936c554f34f7b1f83a2179c3a7ac5cd`.


## Video scene analysis handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/video_scene_change_detector.hpp`, `WindowsNext/Source/Core/video_scene_analysis_pipeline.hpp`, and `WindowsNext/Tests/video_scene_change_detector_test.cpp`. The detector computes normalized per-channel RGB histograms from bounded RGBA frames and reports candidate scene-cut timestamps when histogram distance crosses a configurable threshold and minimum scene spacing is satisfied. It rejects malformed image buffers, non-monotonic timestamps and invalid options, and caps analyzed frames. The pipeline composes this detector with the existing bounded frame sequence extractor and forwards each sampled frame to a caller-owned thumbnail consumer; it does not invent thumbnail persistence or retain the entire video in memory.

The test covers a hard cut, minimum scene spacing, a same-bin low-change frame, malformed pixel data, duplicate timestamps, frame caps, invalid histogram settings and end-to-end pipeline sampling/thumbnail callbacks.

**Claude handoff required:** register `video_scene_change_detector_test` in `WindowsNext/CMakeLists.txt`; compile/run it and verify Windows frame extraction using a real media fixture. Thumbnail file persistence and GUI scene-list integration remain separate work. Codex has not compiled or executed these changes. Commits: `33093b8245d8ca1745991030891ba1267b1ab410`, `89c3e863af328d1f9ad3faa63ac38a7da5ac6a2f`, `6b615ac2b9530aaee41ca7411c6ccfad2045005d`, `b518ee92496f9dce75293fb7e10c0afa888d94d3`, `53bf2bc86ba84feda23fe594cf10320c75327a34`.


## Editable video scene list handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/video_scene_list.hpp` and `WindowsNext/Tests/video_scene_list_test.cpp`. The list builds ordered editable scene records from a completed scene-analysis result and source video asset ID. Each record retains source in/out timestamps separately from its editable timeline start, has a stable deterministic ID within the source/cut ordering, and supports rename, timeline move/reorder, thumbnail relative-path assignment, lookup and removal. Thumbnail paths are constrained to safe project-relative paths. Invalid or incomplete analysis is rejected without replacing the existing list.

The test covers cut-to-scene conversion, source timestamp preservation, rename, safe/unsafe thumbnail paths, timeline reordering, duration limits, removal, and invalid analysis preserving existing records.

**Claude handoff required:** register `video_scene_list_test` in `WindowsNext/CMakeLists.txt` and run it. PNG thumbnail file generation, durable project serialization, and GUI scene-list integration remain outstanding; this change only stores the safe relative thumbnail reference. Codex has not compiled or executed the test. Commits: `b4510cfce538644ddef63b2cdf668423aae9fe65`, `a2b776855454dbae1e1e3c5b1bff3d2e04bf080c`.


## Windows scene thumbnail persistence handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/windows_video_scene_thumbnail_store.hpp`. It uses the existing WIC PNG encoder, downsizes RGBA frames to a configurable maximum dimension (default 512; accepted range 1–2048), writes to `Thumbnails/VideoScenes/scene_<id>.png` under the project, verifies the canonical destination remains inside the project root, atomically renames a temporary PNG into place, refuses to overwrite an existing thumbnail, and records a project-relative path in the matching `VideoSceneList` record. It also supports deleting the thumbnail and clearing the scene's reference.

Extended the existing Windows `image_wic_test` source (already registered under the full test suite) to exercise a 128x64 frame downsampled to 64x32, PNG round-trip, duplicate-write rejection and deletion/reference cleanup. No CMake change was made because Claude owns CMake/CI and the existing WIC test target is reused.

**Claude handoff required:** run `image_wic_test` on Windows with `MTB_FULL_TEST_SUITE=ON`, confirm PNG round-trip and file lifecycle, and compile the new header in the Windows x64 target. Codex has not run Windows compilation or tests. Commits: `d8ff5db51144613d92e10752410b3b4471fea6ba`, `1a2902c84fa7cb8716ac4092ba298ef487d7ebb3`, `1a731efa4bda7abafbb61607e249f58ee703f2b3`, `a95223a093318275a39e26cf15db078ab07739d8`.


## Video scene-list persistence handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/video_scene_persistence.hpp` and `WindowsNext/Tests/video_scene_persistence_test.cpp`. The versioned `MTBVIDEO_SCENES 1` stream format saves each scene's ID, source video asset ID, source in/out timestamps, timeline start, editable name and project-relative thumbnail path. Loading is transactional: it builds a candidate list and replaces the destination only after every record validates and the input has no trailing data. It enforces a 10,000-scene cap and reuses `VideoSceneList::add` validation for IDs, durations, names and safe thumbnail paths.

The focused test covers round-trip persistence, timestamp/name/thumbnail restoration, truncated input, duplicate IDs, traversal paths, unknown versions and trailing data. This is a stream serializer only; writing it into the project directory and integrating it into `HybridProjectSession::save_project/load_project` remain outstanding.

**Claude handoff required:** register `video_scene_persistence_test` in `WindowsNext/CMakeLists.txt`, run the focused test and Windows x64 smoke build. Codex has not compiled or executed it. Commits: `73887740c078e923b27b95dfbbb6734e70400176`, `ef70833f5fcfe7756c96fc5add03e21898ddf62f`.


## Clone Mode project-session integration — 2026-12-15

Codex integrated the editable video scene list into the shared project session and project persistence format.

- `HybridProjectSession` now owns a `mtb::media::VideoSceneList`, exposes const/non-const accessors, and clears it when a new project session is created.
- Project save format advanced from `MTBHYBRID 7` to `MTBHYBRID 8`. Version 8 appends a bounded (8 MiB) quoted `MTBVIDEO_SCENES 1` payload containing scene IDs, source video asset IDs, source in/out timestamps, timeline starts, names and project-relative thumbnail references.
- Loading accepts legacy versions 1–7 unchanged. Version 8 scene data is parsed into a candidate list and committed only after all records validate; the existing candidate-session transaction ensures a bad scene block cannot partially replace the destination project.
- Updated `hybrid_project_persistence_test.cpp` to check scene round-trip and preserve version 7 and version 6 compatibility.

**Claude handoff required:** add/confirm CMake registration for `video_scene_persistence_test` and update the existing `hybrid_project_persistence_test` target (source changed). Run focused tests and Windows x64 smoke build. Codex has not compiled or executed these changes. The serializer stores thumbnail paths; reopening and validating actual thumbnail files against the project root, automatic thumbnail regeneration, and Clone Mode GUI wiring remain outstanding.

Commits: `739e38492c1a5361c55ae00514f06b5f1f9060f2`, `3c3c8aa0d513257674a066155570aa11b8169db1`, `2ce95887c52cd6c9a1fc19e5906f24534a6000c3`.


## Clone Mode thumbnail recovery validation — 2026-12-15

Codex added `WindowsVideoSceneThumbnailStore::validate_thumbnails(VideoSceneList&)` in `WindowsNext/Source/Core/windows_video_scene_thumbnail_store.hpp`. It checks each persisted project-relative thumbnail reference on reopen: canonicalizes the path and verifies it remains under the project root, requires a regular file, opens it through WIC, confirms PNG container format and checks decoded frame dimensions against the configured thumbnail bound. Missing, invalid, out-of-root, non-PNG or oversized thumbnails have only their stale thumbnail reference cleared; scene IDs, source asset references, source timestamps, names and timeline positions remain unchanged. The method returns counts for valid, missing, invalid and cleared references.

Extended the existing Windows `image_wic_test` to cover a valid PNG, missing file, corrupt/non-PNG file and stale-reference cleanup. CMake ownership remains with Claude; the existing WIC test target is reused.

**Claude handoff required:** run `image_wic_test` on Windows and confirm the new WIC decoder validation compiles and passes. The project-loading caller still needs to invoke `validate_thumbnails` after restoring a session and before presenting the Clone Mode scene list. Thumbnail regeneration from the original source video is not implemented by this change. Codex has not compiled or executed the Windows test.

Commits: `03fc9d18190e5f7e7df2765184f13bec8d8f9df6`, `f08c5a4c644ddc9b5a38497361dd55d32ecfebc3`.


## Clone Mode source-video asset recovery handoff — 2026-12-15

Codex added `AssetKind::Video` (appended to preserve existing enum values) and updated catalog/project deserialization validation to accept it. Added `WindowsNext/Source/Core/video_source_asset_resolver.hpp` with a project-root-scoped resolver that validates catalog type, resolves relative paths, canonicalizes files, rejects path traversal/symlink escapes and non-regular files, and reports missing source media without mutating the catalog. Explicit reconnect accepts only an existing absolute file inside the project root and updates only the asset's relative path; the asset ID, logical name and existing content hash remain intact. No hash is invented.

`HybridProjectSession` now exposes resolve/reconnect helpers, and tests were added in `video_source_asset_resolver_test.cpp` plus video-kind coverage in `sim_make_asset_catalog_test.cpp`. The resolver test covers valid lookup, missing media, explicit relocation, wrong asset kind, invalid reconnect paths, and symlink escape where the host supports symlink creation.

**Claude handoff required:** register `video_source_asset_resolver_test` in `WindowsNext/CMakeLists.txt` and run it in the Windows x64 suite. Confirm project persistence round-trip for the new Video enum value (the deserializer bound was updated). The reconnect flow is explicit; automatic media search by content hash is not implemented because this module does not calculate or verify hashes. Scene-to-video asset existence validation and UI reconnect prompts remain follow-up wiring. Codex has not compiled or executed these changes.

Commits: `5deffad2ee02dbb008ecaee5facdccc724931894`, `c57a498236dc6b57cfef81f75475169b19df2ef8`, `a12df2dfe28f8345a5fb26df1218f33db8226db8`, `a226e51a282dac27970d48f47f346faf91f40b76`, `ae5a0d393b06a224dd3d2c4aee067281506feb8a`, `13bfd2163112ef56f46eac2eccbfb948bba5724d`.


## Clone Mode scene-to-video validation handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/video_scene_asset_binding.hpp` and `WindowsNext/Tests/video_scene_asset_binding_test.cpp`. The validator checks each scene's source asset exists, is the dedicated Video kind, is in Imported state, resolves to an existing file within the project root, and has a readable nonzero source duration supplied by the media backend. It rejects scenes whose source end timestamp exceeds that duration. It reports per-scene issues without mutating scene metadata or guessing a duration.

The source resolver now explicitly refuses Pending/Failed video assets for both resolve and reconnect operations (`AssetNotImported` status). `HybridProjectSession` exposes a templated validation entry point so the real video decoder can provide duration without coupling the core to a particular codec library.

The focused test covers valid binding, out-of-duration scene, missing file, pending import, wrong asset kind, and unavailable duration.

**Claude handoff required:** register `video_scene_asset_binding_test` in `WindowsNext/CMakeLists.txt` and run it. Connect the duration callback to the actual media metadata/decoder service; this change deliberately does not pretend to read MP4 duration itself. The resolver and validator changes have not been compiled or executed by Codex. UI error display and thumbnail regeneration after reconnection remain outstanding.

Commits: `7aa4f6445e4d5ea42e8acf4cdd4291db7e6021a3`, `5803cdd04b7b70348ee441ad15f7802fb2a26214`, `2b0cd1a649ae4b51fe47944446332e0f079229fd`, `0cfb12c2ee92eb8bbff4742f885b4ac88d152fde`, `831733bf96c222b8a16da19d78b6ff795e768c91`.


## Clone Mode editable scene timeline model handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/video_scene_timeline_editor.hpp` and `WindowsNext/Tests/video_scene_timeline_editor_test.cpp`, then exposed a timeline-editor factory from `HybridProjectSession`. The editor operates directly on the session's persisted `VideoSceneList`, so timeline edits use the existing project save format.

Supported operations: select scene, move/reorder on timeline, trim source in/out independently of timeline position, duplicate with a new ID and timeline position, delete, undo and redo. History is bounded to 100 snapshots. Invalid edits are rejected before mutation. Duplicate scenes intentionally clear the old thumbnail reference so two scenes cannot accidentally share a file that deleting one would remove.

Tests cover selection, timeline movement, source trim, duplicate/delete, undo/redo, invalid IDs and independent thumbnail references.

**Claude handoff required:** register `video_scene_timeline_editor_test` in `WindowsNext/CMakeLists.txt` and run it; build the Windows x64 app. This is the timeline editing model, not the rendered GUI: drag/drop hit-testing, thumbnail-strip rendering, preview surface, autosave debounce and visual undo/redo controls remain to be wired by the AppShell owner. Codex has not compiled or executed this test.

Commits: `af454494a1df201f140d633692276d2981e3f115`, `b3bc5b2f5fd5cd423adc8e182b27c1762efd828f`, `9c4be1a39705e334ec89da575bc9ed0f334cd1d8`, `edd570f53006aee97b3e254641d646f23e8f2a40`, `fff400a61f48064a2c88e2ba62d5e1aec8191c69`, `96f4acfda25bf587ae9abac77237c144c1554f1c`.


## Clone Mode timeline layout geometry handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/video_scene_timeline_layout.hpp` and `WindowsNext/Tests/video_scene_timeline_layout_test.cpp`. The layout helper maps source-scene duration and timeline start into viewport rectangles using configurable origin, horizontal scroll, pixels-per-second, row height and gap. It also provides x-to-time and time-to-x conversion and reverse-order rectangle hit testing. Non-finite or out-of-range viewport settings are rejected; hit testing rejects non-finite pointer coordinates.

This is UI-independent geometry for the AppShell renderer, not a rendered GUI. The AppShell owner still needs to draw thumbnail strips, labels, selection outlines and drag handles, route pointer events to `VideoSceneTimelineEditor`, and connect the preview surface.

**Claude handoff required:** register `video_scene_timeline_layout_test` and `video_scene_timeline_editor_test` in `WindowsNext/CMakeLists.txt`; compile and run both plus the Windows x64 app. Codex has not compiled or executed these tests.

Commits: `2faa1d43174a23dbebf7e6b4ce04b2e5036798c3`, `241a80020a01697261078570d2819274e42a2ba3`.


## Clone Mode scene preview transport handoff — 2026-12-15

Codex added `WindowsNext/Source/Core/video_scene_preview_controller.hpp` and `WindowsNext/Tests/video_scene_preview_controller_test.cpp`, and exposed a preview-controller factory from `HybridProjectSession`.

The controller selects scenes, seeks within the selected source in/out range, seeks by normalized fraction, navigates previous/next scene, and emits a decoder-neutral request containing scene ID, source video asset ID and source timestamp. It never mutates persisted scene in/out or timeline values. If the selected scene is removed externally, the next request safely clears the stale selection. The AppShell video backend still owns decoder opening, frame presentation and rendering.

**Claude handoff required:** register `video_scene_preview_controller_test` in `WindowsNext/CMakeLists.txt`; compile/run it with the timeline editor/layout tests. AppShell should consume preview requests, resolve the source asset through `HybridProjectSession::resolve_video_source`, and forward the asset path and timestamp to its existing MP4 preview backend. The visible preview panel, thumbnail strip, property controls and autosave remain AppShell work. Codex has not compiled or executed the new test.

Commit: `b726f43784d5f0d08c333a4814d4d92d05c0dd89`, `c6d9694cfa8fd01e1f0cf16ba5d4e6ecf7d17a71`, `f2a599f988d64091c7f0e046def40a8cc32cd31e`.


## Clone Mode scene properties and autosave-dirty tracking — 2026-12-15

Codex extended `VideoSceneTimelineEditor` with property-panel operations: rename scene, set thumbnail reference and clear thumbnail reference. These use candidate copies so invalid changes do not mutate the scene list, and all accepted edits participate in undo/redo. The editor now tracks a monotonically increasing revision, exposes `is_dirty()`, and provides `mark_saved()` for the persistence owner to acknowledge a successful save. Undo/redo also increment the revision, so reverting content still correctly triggers a save.

Updated `video_scene_timeline_editor_test.cpp` to cover rename validation, thumbnail path validation, thumbnail undo/redo, and dirty revision acknowledgement.

**Claude handoff required:** register/update `video_scene_timeline_editor_test` in `WindowsNext/CMakeLists.txt`, run it and the other Clone Mode tests. AppShell property panel should call these editor methods; invoke project save/debounce when `is_dirty()` is true, and call `mark_saved()` only after persistence succeeds. Do not mark clean on a failed save. This is still model-level integration, not a rendered GUI. Codex has not compiled or executed the test.

Commits: `c23789ddd747cc35be39b1b4a7a18c8318186a56`, `27e1101abb938c9e68222bd4d08f273021176d53`, `b027e7b5f6a83371569e388a0260e7f38522587d`, `b0e1d684fa0c4867343a17e7d9c0ed0d35029c1e`.


## Clone Mode debounced autosave and recovery snapshots — 2026-12-15

Codex added `WindowsNext/Source/Core/video_scene_autosave.hpp` and `WindowsNext/Tests/video_scene_autosave_test.cpp`.

- `VideoSceneAutosaveDebouncer` provides a clock-injected 1.2-second default debounce without creating a worker thread or timer.
- `request_video_scene_autosave` schedules a save only when the timeline editor is dirty.
- `VideoSceneRecoveryStore` writes a bounded (8 MiB) versioned scene snapshot beneath `Recovery/video_scenes.autosave`, using a temporary file and rename, retaining the previous committed snapshot as `.bak`.
- Restore validates the primary snapshot and falls back to the previous committed backup when the primary is missing, corrupt or invalid. Loading is transactional and leaves the destination unchanged if neither snapshot can be restored.
- `poll_video_scene_autosave` marks the editor saved and clears the debounce only after the recovery snapshot has been committed successfully.

The focused test covers debounce timing, scene persistence, backup creation, corrupt-primary fallback, invalid snapshot rejection and snapshot cleanup.

**Claude handoff required:** register `video_scene_autosave_test` in `WindowsNext/CMakeLists.txt`, compile and run it on Windows x64. AppShell must call `request_video_scene_autosave` after editor mutations and `poll_video_scene_autosave` from its UI/event loop; connect recovery restore during Clone Mode project open. This snapshot currently protects the editable scene list, not the entire hybrid project file. Codex has not compiled or executed this test.

Commits: `14461333ae9e7e2245caedbf682f0b66c3bfeade`, `210d24035ae01964f1e0a8abfc6bb9eb63b39f8a`, `2a0b88fed82d043fee1756e0810e5724a0bfe589`, `8744f2c82c341405b6a437daf00eea8a70d76fc8`, `75b8057469e332cb855d3869f4ba79e0540c657c`, `da75b770e8e7b3c86a3bfb5269df12740c39c43d`.


## Clone Mode workspace-state recovery and project-session access — 2026-12-15

Codex extended `video_scene_autosave.hpp` with `VideoSceneWorkspaceState` and versioned `MTBVIDEO_RECOVERY 1` snapshots. Recovery now persists the selected scene ID, timeline horizontal scroll position, preview source timestamp and timeline zoom alongside the serialized scene list. Values are range-checked; the selected scene must exist in the recovered scene list. Invalid workspace metadata rejects the snapshot transactionally and recovery continues to the previous backup. Legacy `MTBVIDEO_SCENES 1` autosave snapshots remain readable with default workspace state.

`poll_video_scene_autosave` now accepts an optional workspace state and writes it with scene changes. `HybridProjectSession` exposes a recovery-store factory and `restore_video_scene_recovery` helper, allowing AppShell to restore scene data and workspace state during project opening.

Updated `video_scene_autosave_test.cpp` to verify selected scene, scroll position, preview position and zoom round-trip, plus rejection of invalid selected-scene IDs and zoom values.

**Claude handoff required:** register `video_scene_autosave_test` in `WindowsNext/CMakeLists.txt`; compile/run the autosave and timeline tests on Windows x64. AppShell still needs to capture and pass live workspace state to `poll_video_scene_autosave`, restore the returned state into timeline selection/viewport and preview controller on project open, and offer a recovery prompt/choice before replacing a session's current scene list. The project-session helper is available, but AppShell invocation is not yet verified. Codex has not compiled or executed the tests.

Commits: `8f446ef498f3a7f1339a9fdf9a758b788321ac9d`, `f7aed5ac6d64f27d04b9f6d1dd5903cf171c16e6`, `dcf0e254a3a81e9e417653bd681eaba698061ec9`, `0eb0d913938370deec6411d5737db01a33c39a44`.


### Follow-up — preview restoration validation

Added `VideoScenePreviewController::restore(scene_id, source_position_ms)` so the AppShell can restore the saved preview playhead only when the timestamp falls inside the selected scene's source in/out range. Invalid restoration clears the partial selection rather than leaving the preview controller in a misleading state. `VideoSceneWorkspaceState::valid` now rejects preview timestamps outside the selected scene and requires a zero preview timestamp when no scene is selected. Added regression cases to the preview-controller and autosave tests.

Commits: `ae22b915f7d87509f60bef960d3867ae9b8e8a58`, `627a4a6e0ff47472ff535e2027b62202815c387d`, `4e90687f0bbb4df832e2eabdd4496c8cd09ff539`, `7895838356c71181f08a9da8810bfdf5da32cb87`.
## Clone Mode timeline handoff — 2026-12-15

Owner explicitly asked Claude to be notified through GitHub. Read [WindowsNext/docs/CLONE_MODE_HANDOFF_20261215.md](WindowsNext/docs/CLONE_MODE_HANDOFF_20261215.md) before the next AppShell change. Codex's separate `codex/clone-mode-foundation-20261215` branch contains a Windows timeline canvas, mouse drag/trim, zoom/scroll, drag undo/redo, decoded PCM waveforms and MP4 thumbnails (latest `a82e7aa`). This branch's `WindowsNext/Source/AppShell/main.cpp` overlaps Claude's assigned Windows UI ownership. Claude must reconcile against its latest `claude-physics-development` AppShell; do not blindly cherry-pick or overwrite. Latest smoke run #1153 was queued, so no build/runtime pass is claimed. Critical action: move MP4 thumbnail decoding out of WM_PAINT into the existing WindowsVideoPreview worker, then run smoke/full regression and manual GUI checks. Codex returns to small non-overlapping Core helpers/tests unless ownership is explicitly changed.
