"""Setup tests with tiny synthetic artifacts and an in-memory Hub substitute."""
import hashlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import Mock, patch

import setup_models
import worker


class SetupTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.comfy = Path(temp.name)
        (self.comfy / "folder_paths.py").touch()
        self.root = self.comfy / "models" / "Trellis2"
        self.root.mkdir(parents=True)
        self.hub = Mock()
        self.files = dict.fromkeys(("pipeline.json", "shape/a_Q4_K_M.gguf", "dinov3/facebook/model.safetensors"),
                                   hashlib.sha256(b"fixture").hexdigest())

    def run_setup(self, *args):
        argv = ["setup_models.py", str(self.comfy), "--quant", "Q4_K_M", *args]
        with patch.object(sys, "argv", argv), patch.object(worker, "FILES", self.files), \
                patch.dict(sys.modules, {"huggingface_hub": self.hub}), patch("builtins.print"):
            setup_models.main()

    def test_offline_missing_inventory(self):
        with patch("sys.stderr", new_callable=io.StringIO) as err, self.assertRaises(SystemExit):
            self.run_setup()
        for name in self.files:
            self.assertIn(name, err.getvalue())
        self.hub.hf_hub_download.assert_not_called()

    def test_conflict_prevents_download(self):
        conflict = self.root / "a_Q4_K_M.gguf"
        conflict.write_bytes(b"original")
        with patch("sys.stderr", new_callable=io.StringIO), self.assertRaises(SystemExit):
            self.run_setup("--download")
        self.hub.hf_hub_download.assert_not_called()
        self.assertEqual(conflict.read_bytes(), b"original")

    def test_failed_check_stops_before_next_file(self):
        (self.root / "pipeline.json").write_bytes(b"fixture")
        def corrupt(repo, name, *, revision, local_dir):
            path = local_dir / name
            path.parent.mkdir(parents=True)
            path.write_bytes(b"incomplete")
        self.hub.hf_hub_download.side_effect = corrupt
        with self.assertRaisesRegex(ValueError, "Unexpected model file"):
            self.run_setup("--download")
        self.hub.hf_hub_download.assert_called_once_with(
            worker.MODEL, "shape/a_Q4_K_M.gguf", revision=worker.REVISION, local_dir=self.root)

    def test_vision_revision_and_offline_reuse(self):
        for name in list(self.files)[:2]:
            path = self.root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(b"fixture")
        def supply(repo, name, *, revision, local_dir):
            path = local_dir / name
            path.parent.mkdir(parents=True)
            path.write_bytes(b"fixture")
        self.hub.hf_hub_download.side_effect = supply
        self.run_setup("--download")
        self.hub.hf_hub_download.assert_called_once_with(
            "Aero-Ex/Dinov3", "facebook/model.safetensors", revision=worker.DINO_REVISION,
            local_dir=self.root / "dinov3")
        self.hub = None
        self.run_setup()
        self.run_setup("--download")


if __name__ == "__main__":
    unittest.main()
