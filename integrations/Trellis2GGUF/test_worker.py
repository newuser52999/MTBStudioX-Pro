"""Offline adapter checks using synthetic PNGs and meshes, without CUDA."""
import hashlib
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

import numpy as np
from PIL import Image
import trimesh
import worker


class TrellisTest(unittest.TestCase):
    def setUp(self):
        env = patch.dict(os.environ)
        env.start()
        self.addCleanup(env.stop)
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        self.png = self.root / "test image.png"
        image = Image.new("RGBA", (64, 64), (0, 255, 0, 0))
        image.paste((255, 0, 0, 255), (10, 12, 42, 52))
        image.save(self.png)

    def test_mask(self):
        image, digest = worker.prepare(self.png)
        self.assertEqual(image.mode, "RGB")
        self.assertEqual(image.size, (44, 44))
        self.assertEqual(image.getpixel((0, 0)), (0, 0, 0))
        self.assertEqual(len(digest), 64)
        for alpha in (0, 255):
            Image.new("RGBA", (32, 32), (0, 0, 0, alpha)).save(self.png)
            with self.assertRaises(ValueError):
                worker.prepare(self.png)

    def test_precision(self):
        for q in worker.QUANTS:
            files = worker.required_files(q)
            gguf = [name for name in files if name.endswith(".gguf")]
            self.assertEqual(len(gguf), 2)
            self.assertTrue(all(name.endswith(f"_{q}.gguf") for name in gguf))
            self.assertEqual(len(files), 12)
        with self.assertRaises(ValueError):
            worker.required_files("FP16")

    def test_integrity(self):
        file = self.root / "shape" / "checkpoint.json"
        file.parent.mkdir()
        file.write_bytes(b"{}")
        with patch.object(worker, "FILES", {"shape/checkpoint.json": hashlib.sha256(b"{}").hexdigest()}):
            worker.verify(self.root, "Q6_K")
            duplicate = self.root / file.name
            duplicate.write_bytes(b"{}")
            with self.assertRaises(ValueError):
                worker.verify(self.root, "Q6_K")
            duplicate.unlink()
            file.write_bytes(b"changed")
            with self.assertRaises(ValueError):
                worker.verify(self.root, "Q6_K")

    def test_pipeline(self):
        factory = Mock()
        pipe = factory.from_pretrained.return_value
        pipe.run.return_value = ["mesh"]
        image, _ = worker.prepare(self.png)
        self.assertEqual(worker.run_pipeline(factory, self.root, image, "Q5_K_M"), "mesh")
        factory.from_pretrained.assert_called_once_with(
            str(self.root), enable_gguf=True, gguf_quant="Q5_K_M", keep_models_loaded=False)
        pipe.cuda.assert_called_once()
        self.assertTrue(pipe.low_vram)
        self.assertFalse(pipe.run.call_args.kwargs["generate_texture_slat"])
        self.assertEqual(pipe.run.call_args.kwargs["pipeline_type"], "512")

    def test_job(self):
        box = trimesh.creation.box(extents=(1, 2, 3))
        dest = self.root / "model.glb"
        argv = ["worker", "--approved", "--model", str(self.root), "--front", str(self.png),
                "--output", str(dest), "--quant", "Q8_0"]
        with patch.object(sys, "argv", argv), patch.object(
                worker, "generate", return_value=(box.vertices, box.faces)) as generate:
            worker.main()
            with self.assertRaises(FileExistsError):
                worker.main()
            generate.assert_called_once()
        data = dest.read_bytes()
        tree = json.loads(data[20:20+int.from_bytes(data[12:16], "little")])
        self.assertIn(worker.REVISION, str(tree))
        self.assertIn("Q8_0", str(tree))
        mesh = trimesh.load(dest, force="mesh")
        np.testing.assert_allclose(mesh.extents, (1, 3, 2))
        self.assertTrue(mesh.is_volume)

    def test_runtime_resolution(self):
        for quant in worker.QUANTS:
            files = [self.root / name for name in worker.required_files(quant)]
            def resolve(stem, enable_gguf, gguf_quant):
                cfg, = [p for p in files if p.name == stem + ".json"]
                model, = [p for p in files if p.name.startswith(stem) and p != cfg]
                self.assertEqual(gguf_quant, quant)
                self.assertEqual(enable_gguf, model.suffix == ".gguf")
                return cfg, model, enable_gguf

            manager = Mock()
            manager.resolve_local_path.side_effect = resolve
            worker.check_resolution(manager, self.root, quant)
            self.assertEqual(manager.resolve_local_path.call_count, 4)

    def test_runtime_rejects_fallback(self):
        manager = Mock()
        manager.resolve_local_path.return_value = ("config.json", "fallback.gguf", True)
        with self.assertRaisesRegex(RuntimeError, "Unexpected Aero-Ex model selection"):
            worker.check_resolution(manager, self.root, "Q6_K")

    def test_offline_before_dependency_imports(self):
        argv = ["worker", "--check-runtime", "--model", str(self.root), "--quant", "Q4_K_M"]
        keys = ("HF_HUB_OFFLINE", "TRANSFORMERS_OFFLINE", "HF_HUB_DISABLE_TELEMETRY")
        os.environ.update(dict.fromkeys(keys, "0"))
        observed = []
        def observe(name):
            observed.append((name, tuple(os.environ[key] for key in keys)))

        with patch.object(sys, "argv", argv), patch.object(worker, "load_runtime", return_value=(Mock(), Mock())), \
                patch.object(worker, "required_files", return_value={}), patch("builtins.print"), \
                patch("importlib.import_module", side_effect=observe):
            worker.main()
        self.assertTrue(observed)
        for name, flags in observed:
            self.assertEqual(flags, ("1", "1", "1"), name)

    def test_output_created_during_generation_is_preserved(self):
        dest = self.root / "new.glb"
        argv = ["worker", "--approved", "--model", str(self.root), "--front", str(self.png),
                "--output", str(dest), "--quant", "Q6_K"]
        def generate(*args):
            dest.write_bytes(b"other job")
            box = trimesh.creation.box()
            return box.vertices, box.faces
        with patch.object(sys, "argv", argv), patch.object(worker, "generate", side_effect=generate):
            with self.assertRaises(FileExistsError):
                worker.main()
        self.assertEqual(dest.read_bytes(), b"other job")

    def test_runtime_check_never_generates(self):
        argv = ["worker", "--check-runtime", "--model", str(self.root), "--quant", "Q4_K_M"]
        runtime = Mock()
        runtime.cuda.get_device_name.return_value = "test GPU"
        with patch.object(sys, "argv", argv), patch.object(worker, "generate") as generate, \
                patch.object(worker, "required_files", return_value={}), \
                patch.object(worker, "load_runtime", return_value=(runtime, Mock())), \
                patch("builtins.print") as output, patch("importlib.import_module"):
            worker.main()
            generate.assert_not_called()
            self.assertIn("Inference not run", output.call_args.args[0])

    def test_runtime_check_lists_independent_failures(self):
        with patch.object(worker, "load_runtime", side_effect=RuntimeError("No CUDA")), \
                patch("importlib.import_module", side_effect=ImportError("missing dependency")):
            with self.assertRaises(RuntimeError) as caught:
                worker.check_runtime(self.root, "Q6_K")
        for message in ("pipeline.json", "Q6_K.gguf", "No CUDA", "missing dependency"):
            self.assertIn(message, str(caught.exception))

    def test_collapsed_triangles(self):
        vertices = np.array([[0, 0, 0], [1, 0, 0], [2, 0, 0], [1, 1, 0],
                             [1 + 1e-10, 1, 0]], dtype=float)
        for face in ([0, 0, 1], [0, 1, 2], [0, 3, 4]):
            with self.assertRaisesRegex(ValueError, "non-degenerate"):
                worker.encode(vertices, [face], "test", "Q4_K_M")

    def test_mixed_mesh_across_chunk_boundary(self):
        vertices = np.array([[0, 0, 0], [1, 0, 0], [0, 1, 0], [90, 0, 0]])
        faces = np.zeros((65537, 3), dtype=np.int32)
        faces[-1] = [0, 1, 2]
        dest = self.root / "clean.glb"
        dest.write_bytes(worker.encode(vertices, faces, "test", "Q6_K"))
        mesh = trimesh.load(dest, force="mesh", process=False)
        self.assertEqual(len(mesh.faces), 1)
        self.assertEqual(len(mesh.vertices), 3)
        np.testing.assert_allclose(mesh.extents, [1, 0, 1])

    def test_coordinate_limits(self):
        for dtype in (np.int8, np.int16, np.int32, np.int64, np.float32, np.uint8):
            with self.subTest(dtype=dtype):
                vertices = np.eye(3, dtype=dtype)
                vertices[0, 0] = 100 if dtype == np.uint8 else -100
                self.assertTrue(worker.encode(vertices, [[0, 1, 2]], "hash", "Q6_K").startswith(b"glTF"))
                invalid = [101]
                if np.issubdtype(dtype, np.signedinteger):
                    invalid.append(np.iinfo(dtype).min)
                if dtype != np.uint8:
                    invalid.append(-101)
                for value in invalid:
                    vertices[0, 0] = value
                    with self.assertRaisesRegex(ValueError, "Invalid or oversized"):
                        worker.encode(vertices, [[0, 1, 2]], "hash", "Q6_K")

    def test_invalid_geometry(self):
        v = np.eye(3)
        for f in [np.array([[0, 1, 3]]), np.array([[-1, 1, 2]]), np.zeros((1, 3))]:
            with self.assertRaises(ValueError):
                worker.encode(v, f, "hash", "Q8_0")
        v[0, 0] = np.nan
        with self.assertRaises(ValueError):
            worker.encode(v, np.array([[0, 1, 2]]), "hash", "Q8_0")


if __name__ == "__main__":
    unittest.main()
