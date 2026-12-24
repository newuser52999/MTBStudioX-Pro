"""CPU contract checks. No Tencent weights or CUDA required."""
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

from PIL import Image
import trimesh
import worker


class WorkerTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.front, self.back = self.root / "front.png", self.root / "back.png"
        Image.new("RGBA", (16, 16), "red").save(self.front)
        Image.new("RGBA", (16, 16), "blue").save(self.back)

    def test_views(self):
        for views in ({"front": self.front}, {"back": self.back, "left": self.front},
                      {"front": self.front, "right": self.front}):
            with self.assertRaises(ValueError):
                worker.inputs(views)
        Image.new("RGBA", (16, 16)).save(self.back)
        with self.assertRaises(ValueError):
            worker.inputs({"front": self.front, "back": self.back})

    def test_bad_model_and_geometry(self):
        (self.root / "config.yaml").write_text("wrong model")
        with self.assertRaises(ValueError):
            worker.generate(self.root, {})
        mesh = trimesh.creation.box()
        mesh.vertices[0, 0] = float("nan")
        with self.assertRaises(ValueError):
            worker.encode(mesh, {})

    def test_job(self):
        output = self.root / "result.glb"
        args = ["worker", "--approved-noncommercial", "--model", str(self.root),
                "--front", str(self.front), "--back", str(self.back), "--output", str(output)]
        with patch.object(sys, "argv", args), patch.object(
                worker, "generate", return_value=trimesh.creation.box()) as generate:
            worker.main()
            self.assertEqual(set(generate.call_args.args[1]), {"front", "back"})
            with self.assertRaises(FileExistsError):
                worker.main()
        data = output.read_bytes()
        self.assertEqual(data[:4], b"glTF")
        tree = json.loads(data[20:20+int.from_bytes(data[12:16], "little")])
        self.assertIn(worker.REVISION, str(tree))
        self.assertEqual(len(trimesh.load(output, force="mesh").faces), 12)


if __name__ == "__main__":
    unittest.main()
