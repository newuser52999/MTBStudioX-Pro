"""Run a seven-hour accelerated A/V test. No output device is opened."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

SECONDS = 7 * 3600
FIXTURE = Path(__file__).resolve().parents[2] / 'WindowsNext/Tests/fixtures/timeline_sound.mp4'


def verify(probe, ffmpeg, folder):
    def decode(*args):
        return subprocess.check_output([ffmpeg, '-nostdin', '-v', 'error', '-xerror', *map(str, args)],
                                       cwd=folder, timeout=600)

    # Reuse the checked-in one-second colour transition and AAC pulse. Trim
    # priming/padding once before replication, avoiding per-loop sample drift.
    pcm = decode('-i', FIXTURE, '-map', '0:a', '-af', 'atrim=end_sample=48000',
                 '-ar', 48000, '-ac', 1, '-f', 's16le', '-')
    if len(pcm) != 96000:
        raise ValueError('unexpected reference recording duration')
    import wave
    with wave.open(str(folder / 'audio.wav'), 'wb') as f:
        f.setparams((1, 2, 48000, 48000 * SECONDS, 'NONE', 'NONE'))
        minute = pcm * 60
        for _ in range(SECONDS // 60):
            f.writeframesraw(minute)
    decode('-stream_loop', SECONDS - 1, '-i', FIXTURE, '-map', '0:v:0', '-c:v', 'copy', 'video.mp4')
    # Independently check every presentation timestamp in integer timebase units.
    ffprobe = Path(ffmpeg).with_name('ffprobe.exe' if os.name == 'nt' else 'ffprobe')
    entries = subprocess.check_output([ffprobe, '-v', 'error', '-select_streams', 'v:0',
                                      '-show_entries', 'stream=time_base:packet=pts',
                                      '-of', 'csv=p=0', 'video.mp4'], cwd=folder, timeout=180, text=True)
    *timestamps, base = entries.strip().splitlines()
    num, den = map(int, base.split('/'))
    if len(timestamps) != 10 * SECONDS or any(10 * pts * num != i * den
                                              for i, pts in enumerate(sorted(map(int, timestamps)))):
        raise ValueError('video presentation timestamps drifted, skipped or repeated')
    pixels = decode('-i', 'video.mp4', '-vf', 'format=rgb24,crop=1:1:32:16',
                    '-fps_mode', 'passthrough', '-f', 'rawvideo', '-')
    frames = bytearray()
    for i in range(0, len(pixels), 3):
        r, g, _ = pixels[i:i+3]
        if i // 3 % 10 < 5 and r > 150 and g < 100:
            frames.append(ord('R'))
        elif i // 3 % 10 >= 5 and g > 150 and r < 100:
            frames.append(ord('G'))
        else:
            raise ValueError(f'wrong reference colour at frame {i//3}')
    (folder / 'frames.txt').write_bytes(frames)
    report = json.loads(subprocess.check_output([probe], cwd=folder, timeout=900))
    if os.name == 'nt' and report['windows_viewport_checks'] != 30:
        raise ValueError('native Windows seek checks missing')
    report['mode'] = 'accelerated offline timeline and mixer'
    report['hardware_output_measured'] = False
    return report


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--probe', type=Path, required=True)
    p.add_argument('--ffmpeg', type=Path, default=shutil.which('ffmpeg'))
    p.add_argument('--output', type=Path, required=True)
    args = p.parse_args()
    with tempfile.TemporaryDirectory(prefix='mtb av ') as tmp:
        if shutil.disk_usage(tmp).free < 3 * 1024**3:
            raise OSError('A/V verification needs 3 GiB of temporary storage')
        report = verify(args.probe.resolve(), args.ffmpeg.resolve(), Path(tmp))
    text = json.dumps(report, indent=2)
    args.output.write_text(text+'\n', encoding='utf-8')
    print(text)


if __name__ == '__main__':
    main()
