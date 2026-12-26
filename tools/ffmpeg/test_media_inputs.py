"""Decode the audio, video and still-image types exposed by the app's dialogs.

Use a general-purpose FFmpeg only to create fixtures. The MTB executable is
used exclusively for decoding and must not need optional third-party codecs.
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

AUDIO = {
    "wav": "pcm_s16le", "flac": "flac", "aac": "aac", "m4a": "aac",
    "mp3": "libmp3lame", "ogg": "libvorbis", "opus.ogg": "libopus",
}
VIDEO = {
    "mp4": ("libx264", "aac"), "mov": ("prores_ks", "pcm_s16le"),
    "mkv": ("libx265", "flac"), "avi": ("mpeg4", "libmp3lame"),
    "webm": ("libvpx-vp9", "libopus"), "m4v": ("libx264", "aac"),
    "vp8.webm": ("libvpx", "libvorbis"), "av1.mp4": ("libaom-av1", "aac"),
}
IMAGES = {"png": "png", "jpg": "mjpeg", "tif": "tiff", "exr": "exr"}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ffmpeg", required=True)
    parser.add_argument("--reference", required=True)
    args = parser.parse_args()
    tested = str(Path(args.ffmpeg).resolve())
    reference = str(Path(args.reference).resolve())
    common = ["-nostdin", "-v", "error", "-xerror", "-y"]
    failures = []
    with tempfile.TemporaryDirectory() as folder:
        def check(name, create):
            subprocess.run([reference, *common, *create, name], cwd=folder,
                           check=True, timeout=120)
            result = subprocess.run(
                [tested, *common, "-i", name, "-f", "framemd5", "decoded.md5"],
                cwd=folder, capture_output=True, text=True, timeout=120
            )
            digest = Path(folder, "decoded.md5")
            ok = result.returncode == 0 and digest.exists() and any(
                line and not line.startswith("#") for line in digest.read_text().splitlines()
            )
            print(("PASS" if ok else "FAIL"), name,
                  "" if ok else result.stderr.strip()[:300])
            if not ok:
                failures.append(name)

        sine = ["-f", "lavfi", "-i", "sine=sample_rate=48000", "-t", "1"]
        picture = ["-f", "lavfi", "-i", "testsrc2=size=128x72:rate=12"]
        for ext, codec in AUDIO.items():
            check(f"sound.{ext}", [*sine, "-c:a", codec])
        for ext, (video_codec, audio_codec) in VIDEO.items():
            extra = ["-cpu-used", "8"] if video_codec == "libaom-av1" else []
            pixel = "yuv422p10le" if video_codec == "prores_ks" else "yuv420p"
            check(f"clip.{ext}", [*picture, *sine, "-pix_fmt", pixel,
                                  "-c:v", video_codec, *extra, "-c:a", audio_codec,
                                  "-ar", "48000"])
        for ext, codec in IMAGES.items():
            check(f"still.{ext}", [*picture, "-frames:v", "1", "-update", "1", "-c:v", codec])
    total = len(AUDIO) + len(VIDEO) + len(IMAGES)
    print(f"{total - len(failures)} passed, {len(failures)} failed")
    return int(bool(failures))


if __name__ == "__main__":
    sys.exit(main())
