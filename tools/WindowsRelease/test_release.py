"""Exercise the release checks with synthetic unit inputs only."""
import io
import json
import os
from pathlib import Path
import tempfile
from unittest import mock
import unittest
import zipfile

import verify_sync
from package import validate_sync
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


class SyncOutputTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.addCleanup(os.chdir, Path.cwd())
        os.chdir(tmp.name)
        self.args = ['--probe', 'probe', '--ffmpeg', 'ffmpeg', '--output']

    @mock.patch('verify_sync.verify')
    @mock.patch('sys.stderr', new_callable=io.StringIO)
    def test_reject_other_destinations_before_running_probe(self, stderr, probe):
        for name in ('../sync-windows.json', r'..\sync-windows.json', 'elsewhere.json',
                     str(Path.cwd() / 'sync-windows.json'), 'sync-windows.json:alt'):
            with self.subTest(name=name), self.assertRaises(SystemExit) as error:
                verify_sync.main(self.args + [name])
            self.assertEqual(error.exception.code, 2)
        self.assertIn("invalid choice", stderr.getvalue())
        probe.assert_not_called()
        self.assertEqual(list(Path.cwd().iterdir()), [])

    @mock.patch('sys.stdout', new_callable=io.StringIO)
    @mock.patch('verify_sync.shutil.disk_usage')
    @mock.patch('verify_sync.verify', return_value={'markers': 25200})
    def test_replace_report_without_following_existing_link(self, probe, usage, stdout):
        usage.return_value.free = 4 * 1024**3
        other = Path('keep.txt')
        other.write_bytes(b'original')
        report = Path('sync-windows.json')
        os.link(other, report)
        verify_sync.main(self.args + [report.name])
        probe.assert_called_once()
        self.assertEqual(other.read_bytes(), b'original')
        self.assertEqual(json.loads(report.read_text(encoding='utf-8')), probe.return_value)
        self.assertEqual(json.loads(stdout.getvalue()), probe.return_value)
        self.assertEqual(set(os.listdir()), {other.name, report.name})

    def test_failed_replacement_preserves_last_result(self):
        report = Path('sync-windows.json')
        report.write_bytes(b'previous')
        with mock.patch.object(Path, 'replace', side_effect=OSError), self.assertRaises(OSError):
            verify_sync.write_report('{}')
        self.assertEqual(report.read_bytes(), b'previous')
        self.assertEqual(os.listdir(), [report.name])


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
