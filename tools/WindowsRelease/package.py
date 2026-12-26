"""Assemble same-run release artifacts, without deploying them to another site."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import zipfile

APP = "MTBStudioX Pro Editor/"
REQUIRED = ("MTBStudioX Editor.exe", "MTBStudioX Pro.exe", "resize_rgba.cso",
            "Qt6Widgets.dll", "Qt6Network.dll", "tls/qschannelbackend.dll",
            "platforms/qwindows.dll", "platforms/qoffscreen.dll", "media/ffmpeg.exe",
            "media/ffprobe.exe", "THIRD_PARTY_NOTICES.txt", "Test Cinema GPU.cmd",
            "LICENSE.LGPL-3.0.txt", "LICENSE.GPL-3.0.txt")
GPU = "MTBStudioX-Cinema-GPU-Setup.exe"


def digest(f):
    h = hashlib.sha256()
    for block in iter(lambda: f.read(1024 * 1024), b''):
        h.update(block)
    return h.hexdigest()


# Static rejection check for the bundled tools. A clean scan is not proof of
# provenance or a substitute for review of the pinned FFmpeg build recipe.
_MEDIA = ('media/ffmpeg.exe', 'media/ffprobe.exe')
_FLAGS = (b'--enable-cuda', b'--enable-cuvid', b'--enable-ffnvcodec', b'--enable-nvdec',
          b'--enable-nvenc', b'--enable-libnpp', b'--enable-libvmaf-cuda')
_DLLS = (b'nvcuda.dll', b'nvcuvid.dll', b'nvencodeapi.dll', b'nvencodeapi64.dll',
         b'cudart32_', b'cudart64_', b'cudart.dll')
_MARKERS = _FLAGS + _DLLS + tuple(d.decode('ascii').encode('utf-16-le') for d in _DLLS)
_CONFIG = (b'--enable-static', b'--enable-shared', b'--disable-autodetect')
_OVERLAP = max(map(len, _MARKERS + _CONFIG)) - 1


def check_media(z, names):
    checksums = {}
    errors = []
    for info, name in zip(z.infolist(), names):
        relative = name[len(APP):]
        leaf = relative.rsplit('/', 1)[-1].rstrip(' .').casefold()
        tool = relative in _MEDIA
        if not tool and leaf in ('ffmpeg.exe', 'ffprobe.exe'):
            raise ValueError(f'unexpected media tool: {relative}')
        if not tool and not leaf.endswith('.dll'):
            continue
        # Check DLL names as well as their contents, including shared FFmpeg.
        if any(d in leaf.encode() for d in _DLLS):
            raise ValueError(f'prohibited NVIDIA runtime: {relative}')
        sha = hashlib.sha256()
        tail = b''
        configured = False
        found = set()
        with z.open(info) as stream:
            for block in iter(lambda: stream.read(1024 * 1024), b''):
                if tool and not tail:
                    pe = int.from_bytes(block[60:64], 'little')
                    if not block.startswith(b'MZ') or pe < 64 or block[pe:pe+6] != b'PE\0\0\x64\x86':
                        raise ValueError(f'invalid x64 media executable: {relative}')
                if tool:
                    sha.update(block)
                window = tail + block.lower()
                configured |= any(key in window for key in _CONFIG)
                found.update(key.replace(b'\0', b'').decode('ascii')
                             for key in _MARKERS if key in window)
                tail = window[-_OVERLAP:]
        if found:
            errors.append(f'{relative}: ' + ', '.join(sorted(found)))
        if tool:
            if not configured:
                errors.append(f'{relative}: no recognized FFmpeg build configuration')
            checksums[relative] = sha.hexdigest()
    if errors:
        raise ValueError('unverified or NVIDIA-enabled media: ' + ' | '.join(errors))
    return checksums


def validate_sync(report):
    expected = dict(seconds=25200, markers=25200, sample_rate=48000, verified_frames=252000,
                    seek_resume_checks=30, windows_viewport_checks=30)
    if any(report.get(k) != v for k, v in expected.items()):
        raise ValueError('incomplete seven-hour Windows A/V verification')
    if any(type(report.get(k)) is not int for k in ('min_offset_samples', 'max_offset_samples')):
        raise ValueError('A/V offsets must be integer sample counts')
    if not -48 <= report['min_offset_samples'] <= report['max_offset_samples'] <= 48:
        raise ValueError('A/V marker drift exceeds 1 ms')


def assemble(folder, output, sha, run, ref):
    if not re.fullmatch('[0-9a-f]{40}', sha) or not run.isdecimal():
        raise ValueError('missing full source commit or Actions run ID')
    portable, = folder.glob('MTBStudioX-Pro-Editor-*-x64-portable.zip')
    match = re.fullmatch(r'MTBStudioX-Pro-Editor-(\d+\.\d+\.\d+\.\d+)-x64-portable.zip', portable.name)
    if not match:
        raise ValueError('invalid portable package version')
    version = match[1]
    installer = folder / portable.name.replace('portable.zip', 'setup.exe')
    summary = folder / 'sync-windows.json'
    validate_sync(json.loads(summary.read_text(encoding='utf-8')))
    files = [installer, portable, folder / GPU, summary]
    for exe in (installer, folder / GPU):
        with exe.open('rb') as f:
            if f.read(2) != b'MZ':
                raise ValueError(f'invalid executable: {exe.name}')
    with zipfile.ZipFile(portable) as z:
        names = [i.filename.replace('\\', '/') for i in z.infolist()]
        if z.testzip() or len(names) != len(set(n.casefold() for n in names)):
            raise ValueError('corrupt or ambiguous portable archive')
        for name in names:
            if not name.startswith(APP) or '..' in name.split('/') or ':' in name:
                raise ValueError('invalid portable entry')
        for name in REQUIRED:
            if APP + name not in names or z.infolist()[names.index(APP + name)].file_size == 0:
                raise ValueError(f'missing component: {name}')
        media = check_media(z, names)
    channel = 'main' if ref == 'refs/heads/main' else 'candidate'
    manifest = dict(version=version, source=sha, ref=ref, run=run, channel=channel, media_sha256=media, sha256={})
    for path in files:
        with path.open('rb') as f:
            manifest['sha256'][path.name] = digest(f)
    notes = (f"MTBStudioX Pro for Windows x64   {version}   {channel}\r\n\r\n"
             f"Extract this archive first. For a normal installation run {installer.name}.\r\n"
             "For a portable copy extract the inner portable ZIP and launch MTBStudioX Editor.exe.\r\n"
             "Both include the native runtime, Qt and FFmpeg. Keep their folders intact.\r\n\r\n"
             f"For GPU verification close the editor and run {GPU} instead. This unsigned launcher\r\n"
             "installs or checks the per-user build, renders four films and saves local results.\r\n"
             "Open results contains GPU-report.zip. Review it before sharing. No automatic upload.\r\n"
             "The offline A/V report does not measure speaker or display latency.\r\n")
    output.mkdir(parents=True, exist_ok=True)
    dest = output / f'MTBStudioX-{channel}-{version}-Windows-x64.zip'
    with zipfile.ZipFile(dest, 'w', compression=zipfile.ZIP_STORED) as z:
        z.writestr('Read me.txt', notes)
        z.writestr('manifest.json', json.dumps(manifest, indent=2))
        for path in files:
            z.write(path, path.name)
    with zipfile.ZipFile(dest) as z:
        for name, checksum in manifest['sha256'].items():
            with z.open(name) as f:
                if digest(f) != checksum:
                    raise ValueError(f'checksum mismatch for {name}')
    with dest.open('rb') as f:
        dest.with_suffix('.sha256').write_text(f'{digest(f)}  {dest.name}\n', encoding='ascii')
    print(dest)
    return dest


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('artifacts', type=Path)
    parser.add_argument('output', type=Path)
    for key in ('sha', 'run', 'ref'):
        parser.add_argument('--'+key, required=True)
    args = parser.parse_args()
    assemble(args.artifacts, args.output, args.sha, args.run, args.ref)
