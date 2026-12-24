"""Check a Cinema GPU Setup report locally, without extracting files or uploading logs."""
import argparse
import json
from pathlib import Path
import re
import zipfile

CASES = (('1080p', 'Full HD', 1920, 1080, 216), ('1440p', 'QHD', 2560, 1440, 216),
         ('4k', '4K UHD', 3840, 2160, 216), ('8k', '8K UHD', 7680, 4320, 24))
ENCODERS = {'h264_amf': 'AMD AMF', 'libx264': 'CPU (libx264)',
            'h264_nvenc': 'NVIDIA NVENC', 'h264_qsv': 'Intel Quick Sync'}
SOFTWARE = re.compile('llvmpipe|softpipe|swrast|software|swiftshader|basic render|warp|'
                      'gdi generic|virtualbox|vmware|virgl', re.I)


def one(lines, prefix):
    values = [s[len(prefix):].strip() for s in lines if s.startswith(prefix)]
    if len(values) != 1 or not values[0]:
        raise ValueError(f'expected exactly one {prefix.strip()} entry')
    return values[0]


def verify(path, version=None):
    expected = {'Results.txt', *(k+'/cinema-test.txt' for k, *_ in CASES)}
    with zipfile.ZipFile(path) as z:
        if len(z.namelist()) != len(expected) or set(z.namelist()) != expected:
            raise ValueError('expected the complete four-resolution GPU-report.zip')
        if any(i.file_size > 1024**2 for i in z.infolist()):
            raise ValueError('oversized report')
        logs = {n: z.read(n).decode('utf-8-sig').splitlines() for n in expected}
    summary = logs['Results.txt']
    build = one(summary, 'MTBStudioX    |    Cinema GPU check    |    Build ')
    if not re.fullmatch(r'\d+\.\d+\.\d+\.\d+', build) or (version and version != build):
        raise ValueError('unexpected Windows build')
    if summary.count('4 of 4 GPU tests passed.') != 1 or any(s.startswith('FAIL') for s in summary):
        raise ValueError('GPU suite did not pass all four hardware checks. Review Results.txt')
    rows = []
    for key, label, w, h, count in CASES:
        log = logs[key+'/cinema-test.txt']
        size = f'{w} x {h}'
        header = f'{label}    {size}    {count} frames at 24 fps'
        if summary.count(header) != 1 or one(log, 'Resolution ') != size or one(log, 'RESULT ') != 'PASS':
            raise ValueError(f'{key} resolution or editor self-test failed')
        start = summary.index(header)+1
        section = summary[start:]
        section = section[:section.index('')] if '' in section else section
        renderer = one(log, 'Film renderer ')
        if (one(section, 'OpenGL ') != renderer or SOFTWARE.search(renderer)
                or not re.search(r'\bRadeon(?:\(TM\)|™)?\s+890M\b', renderer, re.I)):
            raise ValueError(f'{key} does not confirm the Radeon 890M film renderer')
        codec = one([s for s in log if not s.startswith('Encoder fallback ')], 'Encoder ')
        if one(section, 'H.264 ') != ENCODERS.get(codec):
            raise ValueError(f'{key} encoder mismatch')
        if (section.count(f'Verified duration and {count} distinct decoded frames.') != 1
                or section.count('PASS    GPU render and decoded film verified.') != 1):
            raise ValueError(f'{key} missing independent MP4 verification')
        rows.append(dict(resolution=key, width=w, height=h, fps=24, frames=count,
                         renderer=renderer, encoder=codec))
    return dict(build=build, source='Cinema GPU Setup text logs', films=rows,
                all_encoded_with_amf=all(r['encoder'] == 'h264_amf' for r in rows))


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('report', type=Path)
    p.add_argument('--version', help='require the exact release build number')
    args = p.parse_args()
    try:
        print(json.dumps(verify(args.report, args.version), indent=2))
    except (ValueError, OSError, RuntimeError, zipfile.BadZipFile) as error:
        p.exit(1, f'Unverified: {error}\n')
