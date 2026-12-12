# Kokoro Voice Provider contract

Upstream example source: https://github.com/hexgrad/kokoro#usage

Provider ID: `kokoro-local` (opt-in, offline-first once installed)
Input: {text UTF-8, language code, voice name, speed, project id, consent/preview flag}.
Output: {WAV file URI inside staging area, samples, sample rate 24000, duration, text/voice/language provenance, model and package versions}.

Validation: nonempty bounded text; language/voice compatibility from installed voice registry; finite speed within approved range; voice and model file path must remain inside trusted local resource directory; bounded output bytes; reject symlinks for importer and path traversal; waveform finite and sample rate/channels match expected constraints. Use a sandboxed worker and cancel/timeouts.

Workflow: 1) user selects Kokoro provider 2) inspect installed package/cache/model terms 3) select voice and language 4) queue local synthesis 5) render temporary WAV 6) listen/preview 7) approve import into AssetDatabase 8) attach generated audio to character/animation/video with undo/versioning.

Windows: account for espeak-ng installation, Python 3.10–3.13 according to pyproject, PyTorch backend installation and device capability. No automatic cloud fallback. CPU path should be tested first, GPUs only with verified compatible PyTorch stack; NPU is a separate future backend, not assumed.

No voice copying, biometric identity matching, API tokens, model binaries, or sample recordings are included in this integration record.
