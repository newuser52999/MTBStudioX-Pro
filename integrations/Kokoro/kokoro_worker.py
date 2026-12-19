#!/usr/bin/env python3
"""Opt-in, local-only Kokoro worker. Reads one JSON request from stdin."""
from __future__ import annotations
import json
import math
import os
from pathlib import Path
import sys
import wave

MAX_TEXT_CHARS = 100_000
MAX_OUTPUT_BYTES = 256 * 1024 * 1024
SAMPLE_RATE = 24_000
ALLOWED_LANGUAGES = {"a", "b", "e", "f", "h", "i", "j", "p", "z"}

def fail(message: str, code: int = 2) -> int:
    print(json.dumps({"ok": False, "error": message}), flush=True)
    return code

def main() -> int:
    try:
        request = json.load(sys.stdin)
    except Exception:
        return fail("invalid_json_request")
    if not isinstance(request, dict):
        return fail("request_must_be_object")
    text = request.get("text")
    language = request.get("language")
    voice = request.get("voice")
    speed = request.get("speed", 1.0)
    staging = request.get("staging_dir")
    output_name = request.get("output_name")
    if not isinstance(text, str) or not text or len(text) > MAX_TEXT_CHARS:
        return fail("invalid_text")
    if language not in ALLOWED_LANGUAGES:
        return fail("unsupported_language_code")
    if not isinstance(voice, str) or not voice or len(voice) > 64 or not voice.replace("_", "").isalnum():
        return fail("invalid_voice_name")
    if isinstance(speed, bool) or not isinstance(speed, (int, float)) or not math.isfinite(speed) or not 0.5 <= speed <= 2.0:
        return fail("invalid_speed")
    if not isinstance(staging, str) or not isinstance(output_name, str):
        return fail("missing_output_location")
    try:
        root = Path(staging).resolve(strict=True)
        if not root.is_dir() or Path(staging).is_symlink():
            return fail("invalid_staging_directory")
        name = Path(output_name)
        if name.is_absolute() or len(name.parts) != 1 or name.name in ("", ".", "..") or name.suffix.lower() != ".wav":
            return fail("invalid_output_name")
        destination = root / name
        if destination.exists() or destination.is_symlink():
            return fail("output_already_exists")
        temporary = root / (name.name + ".partial")
        if temporary.exists() or temporary.is_symlink():
            return fail("partial_output_already_exists")
    except Exception:
        return fail("invalid_output_location")

    # The package and its model/voice cache must already be installed locally.
    # Do not invoke pip, download model weights, or fall back to a remote service.
    try:
        import numpy as np
        import soundfile as sf
        from kokoro import KPipeline
    except Exception:
        return fail("local_kokoro_dependencies_unavailable", 3)
    try:
        pipeline = KPipeline(lang_code=language)
        audio_segments = []
        total_samples = 0
        for _graphemes, _phonemes, audio in pipeline(text, voice=voice, speed=float(speed)):
            samples = np.asarray(audio, dtype=np.float32).reshape(-1)
            if samples.size == 0 or not np.isfinite(samples).all():
                return fail("invalid_audio_segment", 4)
            total_samples += int(samples.size)
            if total_samples * 2 > MAX_OUTPUT_BYTES:
                return fail("output_limit_exceeded", 4)
            audio_segments.append(samples)
        if not audio_segments:
            return fail("no_audio_generated", 4)
        combined = np.concatenate(audio_segments)
        if not np.isfinite(combined).all():
            return fail("non_finite_audio", 4)
        sf.write(str(temporary), combined, SAMPLE_RATE, format="WAV", subtype="PCM_16")
        with wave.open(str(temporary), "rb") as wav:
            if wav.getframerate() != SAMPLE_RATE or wav.getsampwidth() != 2 or wav.getnchannels() not in (1, 2):
                return fail("wav_validation_failed", 4)
            frames = wav.getnframes()
            channels = wav.getnchannels()
        if temporary.stat().st_size > MAX_OUTPUT_BYTES:
            return fail("output_limit_exceeded", 4)
        # Same-directory atomic rename; do not replace an existing destination.
        if destination.exists() or destination.is_symlink():
            return fail("output_already_exists")
        os.replace(temporary, destination)
        print(json.dumps({"ok": True, "path": str(destination), "sample_rate": SAMPLE_RATE,
                          "channels": channels, "samples": frames, "bytes": destination.stat().st_size,
                          "provider": "kokoro-local"}), flush=True)
        return 0
    except Exception as exc:
        try:
            if temporary.exists():
                temporary.unlink()
        except Exception:
            pass
        return fail("synthesis_failed:" + type(exc).__name__, 5)

if __name__ == "__main__":
    raise SystemExit(main())
