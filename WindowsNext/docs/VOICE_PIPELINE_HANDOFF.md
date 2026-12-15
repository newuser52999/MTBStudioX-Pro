# Voice generation pipeline handoff

Date: 2026-12-15
Owner: Codex handoff to Claude for build-system integration

## Finding

The owner supplied a new asynchronous voice-generation pipeline and its regression test in chat. Those files are not present in this branch yet. The existing repository voice implementation is a different, earlier API:

- `WindowsNext/Source/Core/speech_generation_service.hpp` exposes `SpeechProvider`, `SpeechRequest`, `SpeechSynthesisResult`, and `SpeechGenerationService`. It imports encoded WAV bytes through `AudioAssetImporter`.
- `WindowsNext/Source/Core/voice_line_player.hpp` plays imported catalog audio through `AudioMixer`.
- `WindowsNext/Source/Core/dialogue_track.hpp` stores subtitle/dialogue cues and optional voice asset IDs.
- Existing tests are `speech_generation_service_test.cpp`, `voice_line_player_test.cpp`, and `dialogue_track_test.cpp`.

The supplied pipeline instead expects a separate typed audio-buffer API: `SpeechCapabilities`, `SpeechResult`, `SpeechGenerationControl`, and the `SpeechGenerationProvider` concept. It also includes these headers, none of which currently exist in `WindowsNext/Source/Core` on this branch:

- `voice_audio_buffer.hpp`
- `voice_speech_provider.hpp`
- `voice_asset_registry.hpp`
- `voice_audio_storage.hpp`
- `voice_dialogue_sequence.hpp`
- `voice_generation_cache.hpp`
- `voice_generation_queue.hpp`

The supplied test additionally expects the new cache, persistent store, registry, dialogue sequence and queue APIs. It cannot compile by merely adding the two pasted files.

## Required integration sequence

1. Add and test the seven foundational headers above, preserving the current `AudioAssetImporter`, catalog and mixer interfaces. Define explicit ownership/lifetime rules for immutable audio buffers.
2. Reconcile provider contracts. Either adapt the existing `SpeechGenerationService` behind `SpeechGenerationProvider`, or deliberately migrate the call sites. Do not create two unrelated provider-selection systems.
3. Add `voice_generation_service.hpp` and its focused test; verify cache-hit asset identity, cancellation, dialogue attachment and persistence rollback.
4. Add `voice_generation_queue.hpp`, then `voice_generation_pipeline.hpp` and its test. Verify cancellation races, single-consumer finalization, shutdown/join semantics, cache access from worker threads and persistence only on the project-owning thread.
5. Register focused tests in `WindowsNext/CMakeLists.txt`. That file currently sets C++17 globally; the supplied code uses C++20 concepts, `using enum`, defaulted comparisons and `[[nodiscard]]`. Claude owns CMake/CI, so request a targeted C++20 feature setting for these targets or a C++17-compatible adaptation rather than changing the global standard without review.
6. Keep `VoiceLinePlayer` as the playback bridge. Confirm how generated PCM is imported or exposed to `AudioClipView`; do not pass transient sample storage to the mixer.

## Review notes on the proposed pipeline

- The previous draft's `Cancelled` pipeline result is a useful distinction and should be retained.
- Cancellation must be checked before registration and again at the publication boundary. A cancellation arriving during persistence needs a defined policy; do not report cancellation after an asset has already been committed unless rollback is guaranteed.
- `VoiceGenerationCache` is accessed by the background worker and must be thread-safe. The test reads cache counters after completion, which is safe only after the job reaches a terminal state.
- `shutdown()` must be idempotent and join the worker before referenced provider/cache objects can be destroyed.
- Cache hits must still respect cancellation and progress semantics.
- The proposed cache wrapper should preserve the original provider's error and cancellation semantics; invalid audio must never enter the cache.
- The persistence-failure test should use a deterministic invalid destination and confirm both registry rollback and absence of a published file.

## Verification status

No source changes or test runs are claimed for the new pipeline: its required dependency headers are not in this branch. Existing speech-generation, voice playback and dialogue-track files/tests were inspected. The next safe source change is to implement the foundational buffer/provider/registry/storage/cache/queue contracts in small, independently tested commits, then wire the service and pipeline.
