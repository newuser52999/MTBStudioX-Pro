from contextlib import chdir
import io
import json
import tempfile
import subprocess
import sys
import unittest
from pathlib import Path
from unittest.mock import patch
from PIL import Image, ImageDraw
from generate import publish, request, worker, WIDTH, HEIGHT


class VideoTests(unittest.TestCase):
    def test_worker_uses_editor_folder_only(self):
        job = request("test scene", 42, 49)
        payload = json.dumps({k: job[k] for k in ("prompt", "seed", "frames")}).encode()
        with tempfile.TemporaryDirectory() as folder, chdir(folder):
            selected = Path.cwd()
            with (
                patch("generate.sys.stdin") as stdin,
                patch("generate.infer", return_value=[]),
                patch("generate.publish") as save,
                patch("generate.os.startfile", create=True),
                patch("builtins.print"),
            ):
                stdin.buffer = io.BytesIO(payload)
                worker()
                save.assert_called_once_with(selected, job, [])

    def test_export(self):
        job = request("synthetic moving circle", 42, 49)
        job.update(model="test fixture", revision=None, license=None)
        frames = []
        for n in range(49):
            image = Image.new("RGB", (WIDTH, HEIGHT), "#102532")
            ImageDraw.Draw(image).ellipse((30+n*14, 180, 150+n*14, 300), fill="#f89c66")
            frames.append(image)
        with tempfile.TemporaryDirectory() as folder:
            path = publish(Path(folder), job, frames)
            record = json.loads(path.with_name("generation.json").read_text())
            self.assertEqual(record["frames"], 49)
            self.assertTrue(path.stat().st_size)
            with self.assertRaises(ValueError):
                publish(Path(folder), job, frames[:-1])
            self.assertEqual(list(Path(folder).iterdir()), [path.parent])

    def test_worker_rejects_output_path_in_job(self):
        script = Path(__file__).resolve().with_name("generate.py")
        with tempfile.TemporaryDirectory() as folder:
            data = dict(prompt="walk", seed=1, frames=49, folder="../alternate")
            result = subprocess.run([sys.executable, "-I", str(script), "--worker"],
                                    cwd=folder, input=json.dumps(data), text=True,
                                    capture_output=True, timeout=10)
            self.assertNotEqual(result.returncode, 0)
            self.assertIn("Unexpected worker settings", result.stderr)
            self.assertEqual(list(Path(folder).iterdir()), [])

    def test_camera(self):
        from camera_path import MOVES, trajectory
        for move in MOVES:
            rows = trajectory(move, 81).splitlines()[1:]
            self.assertEqual(len(rows), 81)
            self.assertNotEqual(rows[0].split()[7:], rows[-1].split()[7:])
            for i, line in enumerate(rows):
                values = list(map(float, line.split()))
                self.assertEqual(len(values), 19)
                self.assertEqual(values[0], i)
                axes = [values[n:n+3] for n in (7, 11, 15)]
                for a in range(3):
                    for b in range(3):
                        self.assertAlmostEqual(sum(x*y for x,y in zip(axes[a], axes[b])), int(a==b))

    def test_limits(self):
        for args in [(" ", 0, 49), ("scene", -1, 49), ("scene", 0, 48)]:
            with self.assertRaises(ValueError):
                request(*args)


if __name__ == "__main__":
    unittest.main()
