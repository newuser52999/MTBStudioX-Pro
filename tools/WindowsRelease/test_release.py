"""Exercise the release checks with synthetic unit inputs only."""
import io
import hashlib
import json
from pathlib import Path
import tempfile
import unittest
import zipfile

from package import APP, GPU, REQUIRED, assemble, validate_sync
from verify_gpu import verify, CASES, ENCODERS


def fixture(renderer='AMD Radeon(TM) 890M Graphics', encoder='h264_amf', omit=None,
            missing_decode=False, fallback=False):
    data = io.BytesIO()
    lines = ['MTBStudioX    |    Cinema GPU check    |    Build 1.0.0.1']
    with zipfile.ZipFile(data, 'w') as z:
        for key, title, w, h, frames in CASES:
            lines.extend(['', f'{title}    {w} x {h}    {frames} frames at 24 fps',
                          'OpenGL    '+renderer, 'H.264    '+ENCODERS[encoder]])
            if not missing_decode or key != '8k':
                lines.append(f'Verified duration and {frames} distinct decoded frames.')
            lines.append('PASS    GPU render and decoded film verified.')
            if key != omit:
                log = [f'Resolution {w} x {h}', 'Film renderer '+renderer, 'Encoder '+encoder]
                if fallback:
                    log.append('Encoder fallback hardware unavailable')
                log.append('RESULT PASS')
                z.writestr(key+'/cinema-test.txt', '\r\n'.join(log).encode('utf-8-sig'))
        lines.extend(['', '4 of 4 GPU tests passed.'])
        z.writestr('Results.txt', '\r\n'.join(lines).encode('utf-8-sig'))
    data.seek(0)
    return data


def sync_report():
    return dict(seconds=25200, markers=25200, sample_rate=48000, verified_frames=252000,
                seek_resume_checks=30, windows_viewport_checks=30,
                min_offset_samples=-48, max_offset_samples=48,
                mode='accelerated offline timeline and mixer', hardware_output_measured=False)


def binary(config=b'--enable-static --disable-autodetect --enable-amf --enable-libx264'):
    # Simulated PE header and build string, never executed.
    header = bytearray(512)
    header[:2] = b'MZ'
    header[60:64] = (128).to_bytes(4, 'little')
    header[128:134] = b'PE\0\0\x64\x86'
    return bytes(header) + config + b'\0'


class PackageTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.output = self.folder / 'out'
        self.portable = self.folder / 'MTBStudioX-Pro-Editor-1.2.3.4-x64-portable.zip'
        (self.folder / self.portable.name.replace('portable.zip', 'setup.exe')).write_bytes(b'MZ')
        (self.folder / GPU).write_bytes(b'MZ')
        (self.folder / 'sync-windows.json').write_text(json.dumps(sync_report()), encoding='utf8')

    def build(self, overrides):
        entries = dict.fromkeys(REQUIRED, b'present')
        entries.update({'media/ffmpeg.exe': binary(), 'media/ffprobe.exe': binary()})
        entries.update(overrides)
        with zipfile.ZipFile(self.portable, 'w', zipfile.ZIP_DEFLATED) as archive:
            for name, data in entries.items():
                archive.writestr(APP + name, data)
        return assemble(self.folder, self.output, 'a' * 40, '123', 'refs/heads/test')

    def test_reject_nvidia_media_before_output(self):
        for tool in ('media/ffmpeg.exe', 'media/ffprobe.exe'):
            for marker in (b'--enable-cuda-llvm', b'--enable-cuda-nvcc', b'--enable-cuvid',
                           b'--enable-libnpp', b'--enable-ffnvcodec', b'--enable-nvdec',
                           b'--enable-nvenc', b'NVCUDA.DLL', b'nvEncodeAPI64.dll',
                           'nvcuvid.dll'.encode('utf-16-le'), b'cudart64_12.dll'):
                with self.subTest(tool=tool, marker=marker):
                    with self.assertRaisesRegex(ValueError, tool):
                        self.build({tool: binary() + marker})
                    self.assertFalse(self.output.exists())

    def test_reject_boundary_and_both_tools(self):
        # Place different signatures across the 1 MiB read boundary.
        bad = binary().ljust(1024 * 1024 - 5, b'\0')
        with self.assertRaisesRegex(ValueError, 'ffmpeg.exe.*ffprobe.exe'):
            self.build({'media/ffmpeg.exe': bad + b'--enable-cuda-llvm',
                        'media/ffprobe.exe': bad + b'nvcuda.dll'})

    def test_unverified_or_extra_media(self):
        for changes in ({'media/ffmpeg.exe': b'not a program'},
                        {'media/ffprobe.exe': binary(b'')},
                        {'media/ffmpeg.exe': binary().replace(b'PE\0\0', b'BAD!')},
                        {'another/FFPROBE.EXE': binary()},
                        {'media/FFmpeg.exe.': binary()},
                        {'media/avcodec-62.dll': b'nvcuda.dll'},
                        {'media/nvcuda.dll': b'MZ'}):
            with self.subTest(names=changes.keys()), self.assertRaises(ValueError):
                self.build(changes)

    def test_amd_cpu_and_disabled_flags(self):
        media = binary(b'--enable-static --enable-amf --disable-cuda --disable-ffnvcodec '
                       b'--disable-nvenc --disable-nvdec --enable-libx264')
        result = self.build({'media/ffmpeg.exe': media})
        with zipfile.ZipFile(result) as z:
            m = json.loads(z.read('manifest.json'))
        self.assertEqual(m['media_sha256'], {
            'media/ffmpeg.exe': hashlib.sha256(media).hexdigest(),
            'media/ffprobe.exe': hashlib.sha256(binary()).hexdigest()})
        self.assertEqual(m['sha256'][self.portable.name],
                         hashlib.sha256(self.portable.read_bytes()).hexdigest())

    def test_reject_invalid_sample_offsets(self):
        for offset in (False, 0.5, '3', None):
            with self.subTest(offset=offset), self.assertRaises(ValueError):
                validate_sync(dict(sync_report(), min_offset_samples=offset))


class ReleaseTests(unittest.TestCase):
    def test_renderer_and_encoder_are_independent(self):
        self.assertTrue(verify(fixture())['all_encoded_with_amf'])
        r = verify(fixture(encoder='libx264', fallback=True))
        self.assertFalse(r['all_encoded_with_amf'])
        self.assertEqual(sum(f['frames'] for f in r['films']), 672)

    def test_reject_wrong_renderer(self):
        for name in ('llvmpipe (AMD Radeon 890M)', 'AMD Radeon 780M', 'AMD Radeon 890MX'):
            with self.assertRaises(ValueError):
                verify(fixture(name))

    def test_reject_partial_report(self):
        for data in (fixture(omit='4k'), fixture(missing_decode=True)):
            with self.assertRaises(ValueError):
                verify(data)

    def test_reject_different_build(self):
        with self.assertRaises(ValueError):
            verify(fixture(), '1.0.0.2')

    def test_windows_sync(self):
        sample = dict(seconds=25200, markers=25200, sample_rate=48000, verified_frames=252000,
                      seek_resume_checks=30, windows_viewport_checks=30,
                      min_offset_samples=3, max_offset_samples=3)
        validate_sync(sample)
        for change in (dict(windows_viewport_checks=0), dict(markers=25199),
                       dict(max_offset_samples=49), dict(min_offset_samples=-49),
                       dict(min_offset_samples=4)):
            with self.assertRaises(ValueError):
                validate_sync({**sample, **change})


if __name__ == '__main__':
    unittest.main()
