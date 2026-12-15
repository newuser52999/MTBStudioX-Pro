# Kokoro — optional local TTS provider for MTBStudioX Pro

Upstream: https://github.com/hexgrad/kokoro
Reviewed: 2026-12-12. Upstream repository is Apache-2.0 licensed; check the model checkpoint and individual voices' licence/terms before distributing weights in installers. The current Python package advertises version 0.9.4 and Python >=3.10,<3.14.

## Role
Kokoro is an open-weight text-to-speech inference library for spoken dialogue, voice-over, cutscenes, animation, film, narrated previews, and NPC speech. The documented KPipeline produces 24,000 Hz audio samples; it uses Misaki grapheme-to-phoneme plus other dependencies including PyTorch, Transformers and optionally espeak-ng.

## Hybrid integration design
- Provider in the Voice Generator / Audio Studio, independent of AI LLM routing, MTBX and MTB LSR.
- Default OFF, explicitly enable and install Python runtime/model/voices locally. Never silently download weights or upload user scripts.
- Voice name, language code, speed, text, sample rate and output path must be validated; no unchecked command interpolation or shell invocation.
- Generate to project-managed temporary audio; inspect/playback then atomically import approved WAV into shared AssetDatabase with version history/provenance, undo and rollback.
- Keep existing TTS manager functioning and selectable; use CPU fallback when a supported acceleration device is unavailable. Do NOT claim NPU execution: upstream's PyTorch example does not establish a Ryzen XDNA2 NPU backend.
- Optional model-based voice presets only; no impersonation or use of unlicensed voice profiles.

## Practical architecture
An isolated Python worker can import `from kokoro import KPipeline`, initialize by language, generate segments with requested voice and speed, and write WAV at 24000 Hz. A C++ app communicates with the worker via a local process/IPC and validates artifacts before project import. Explicit local model setup may require network during installation; day-to-day rendering should stay offline when dependencies and weights are cached.

## Worker status
- `kokoro_worker.py` implements a one-request JSON stdin/stdout worker; it requires preinstalled local dependencies and writes bounded PCM-16 WAV into a caller-provided staging directory.
- `test_kokoro_worker.py` covers invalid text, path traversal and invalid speed without requiring Kokoro inference.
- No package install, model download, AppShell process launch, AssetDatabase import or live synthesis is performed by this worker commit.

## Status
The source/licence/API reviewed and the optional provider contract registered. No Kokoro package or weights vendored, no live audio generated, no native AppShell wiring. This document alone does not change the main build.
