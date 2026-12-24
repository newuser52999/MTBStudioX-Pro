"""Prepare a movable Movie Studio project from the original 171 export."""
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def verify_assets(root):
    files = sorted(p for p in (root / 'Assets').rglob('*') if p.is_file())
    text = (root / 'Cinema.mtbx').read_text('utf-8')
    for path in files:
        relative = path.relative_to(root).as_posix()
        if f'"{relative}" "{digest(path)}"' not in text:
            raise ValueError(f'Asset digest mismatch: {relative}')
    return len(files)


def run(export, fixture, ffmpeg, verifier, target, mode):
    staging = Path('demo-staging-' + mode).absolute()
    staging.mkdir()
    project = staging / 'Cinema'
    shutil.copytree(export, project)
    if verify_assets(project) != 2:
        raise ValueError('Expected the original model and film')
    film, = project.glob('Assets/Cinema/*/preview.mp4')
    if digest(film) != '72520a2850404fe750800ffeb964a006d94b1b9fe355c12f766e693acf0f3d82':
        raise ValueError('Unexpected 1080p render')
    audio = project / 'Assets' / 'Audio' / 'Cut.wav'
    audio.parent.mkdir()
    # Decode the existing AAC fixture once, retaining the initial silence.
    # Trim only end padding so each clip covers exactly one second.
    subprocess.run([ffmpeg, '-nostdin', '-v', 'error', '-xerror', '-i', fixture, '-map', '0:a:0',
                    '-af', 'atrim=end_sample=48000', '-ar', '48000', '-ac', '1', '-c:a', 'pcm_s16le',
                    '-bitexact', audio], check=True, timeout=30)
    subprocess.run([verifier, mode, digest(audio)], cwd=project, check=True, timeout=90)
    if verify_assets(project) != 3:
        raise ValueError('Missing cut-check audio')
    manifest = project / 'manifest.json'
    meta = json.loads(manifest.read_text(encoding='utf-8'))
    meta.update(asset_files_copied=3, assets=3, timeline_clips=3 if mode == 'continuous' else 5)
    manifest.write_text(json.dumps(meta, indent=4)+'\n', encoding='utf-8')
    guide = Path(__file__).with_name('Playback.txt')
    shutil.copy2(guide, staging / 'Playback.txt')
    target.parent.mkdir(exist_ok=True)
    with zipfile.ZipFile(target, 'w', compression=zipfile.ZIP_DEFLATED) as out:
        for file in sorted(staging.rglob('*')):
            if file.is_file():
                out.write(file, file.relative_to(staging))
    relocated = (Path('Playback test - Ünicode 旅') / mode).absolute()
    with zipfile.ZipFile(target) as z:
        if z.testzip() is not None or len(z.namelist()) != 8:
            raise ValueError(z.namelist())
        z.extractall(relocated)
    root = relocated / 'Cinema'
    if verify_assets(root) != 3:
        raise ValueError('Moved project references did not survive extraction')
    subprocess.run([verifier, mode], cwd=root, check=True, timeout=90)
    print('Verified movable project', digest(target), target.name)


if __name__ == '__main__':
    for mode in ('split', 'continuous'):
        target = Path(sys.argv[5]).resolve() / ('Cinema-' + mode + '.zip')
        run(*(Path(arg).resolve() for arg in sys.argv[1:5]), target, mode)
