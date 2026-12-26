"""Offline regression tests for the FFmpeg CMake bundler."""
import hashlib
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[2]
EDITOR = ROOT / "WindowsNext/Source/Editor"
NAME = "mtbstudiox-ffmpeg-9.1-amf-cpu-win64"
FILES = ("bin/ffmpeg.exe", "bin/ffprobe.exe", "LICENSE", "README.txt", "licenses/zlib.txt")


class BundleFFmpegTests(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.tmp)
        self.cache = self.tmp / "cache"
        self.out = self.tmp / "out"
        self.cache.mkdir()
        shutil.copy(EDITOR / "bundle_ffmpeg.cmake", self.tmp / "bundle_ffmpeg.cmake")

    def archive(self, omit=(), path=None):
        path = path or self.tmp / "media.zip"
        with zipfile.ZipFile(path, "w") as z:
            for name in FILES:
                if name not in omit:
                    z.writestr(f"{NAME}/{name}", f"payload:{name}")
        return path

    def pin(self, archive=None, sha=None):
        if sha is None:
            sha = hashlib.sha256(archive.read_bytes()).hexdigest()
        (self.tmp / "ffmpeg_pin.cmake").write_text(
            f'set(name "{NAME}")\nset(sha "{sha}")\nset(url "")\n', encoding="utf-8"
        )

    def run_cmake(self, archive=""):
        return subprocess.run(
            ["cmake", f"-Darchive={archive}", f"-Dcache={self.cache}",
             f"-Ddestination={self.out}", "-P", str(self.tmp / "bundle_ffmpeg.cmake")],
            capture_output=True, text=True, timeout=60
        )

    def fails(self, result, expected):
        self.assertNotEqual(result.returncode, 0)
        self.assertIn(expected, result.stderr + result.stdout)
        self.assertFalse((self.out / "media/ffmpeg.exe").exists())

    def test_verified_offline_archive_is_copied(self):
        a = self.archive()
        self.pin(a)
        r = self.run_cmake(a)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue((self.out / "media/ffmpeg.exe").is_file())
        self.assertTrue((self.out / "media/ffprobe.exe").is_file())
        self.assertTrue((self.out / "media/licenses/zlib.txt").is_file())

    def test_wrong_hash_is_rejected(self):
        a = self.archive()
        self.pin(sha="0" * 64)
        self.fails(self.run_cmake(a), "is not the pinned")

    def test_missing_offline_archive_is_rejected(self):
        self.pin(sha="0" * 64)
        self.fails(self.run_cmake(self.tmp / "missing.zip"), "does not exist")

    def test_missing_archive_and_url_is_explained(self):
        self.pin(sha="0" * 64)
        self.fails(self.run_cmake(), "no download address is pinned")

    def test_incomplete_archive_is_rejected(self):
        a = self.archive(omit=("bin/ffprobe.exe",))
        self.pin(a)
        self.fails(self.run_cmake(a), "is incomplete")

    def test_stale_extraction_is_not_reused(self):
        a = self.archive()
        self.pin(a)
        self.assertEqual(self.run_cmake(a).returncode, 0)
        broken = self.archive(omit=("bin/ffprobe.exe",))
        self.pin(broken)
        self.fails(self.run_cmake(broken), "is incomplete")


    def test_cached_copy_needs_no_download_url(self):
        a = self.archive(path=self.cache / f"{NAME}.zip")
        self.pin(a)
        r = self.run_cmake()
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_invalid_sha_pin_is_rejected(self):
        self.pin(sha="not-a-sha")
        self.fails(self.run_cmake(), "no valid archive name and SHA-256")

    def test_tampered_cached_archive_is_rejected(self):
        a = self.archive(path=self.cache / f"{NAME}.zip")
        self.pin(a)
        a.write_bytes(a.read_bytes() + b"tamper")
        self.fails(self.run_cmake(), "No copy of")

    def test_stale_licences_are_removed(self):
        a = self.archive()
        self.pin(a)
        self.assertEqual(self.run_cmake(a).returncode, 0)
        stale = self.out / "media/licenses/stale.txt"
        stale.write_text("stale")
        self.assertEqual(self.run_cmake(a).returncode, 0)
        self.assertFalse(stale.exists())

if __name__ == "__main__":
    unittest.main(verbosity=2)
