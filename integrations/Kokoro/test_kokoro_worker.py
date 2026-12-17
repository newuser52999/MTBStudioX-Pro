import json
import subprocess
import sys
import unittest
from pathlib import Path

WORKER = Path(__file__).with_name("kokoro_worker.py")

class WorkerValidationTests(unittest.TestCase):
    def run_request(self, payload):
        return subprocess.run([sys.executable, str(WORKER)], input=json.dumps(payload),
                              text=True, capture_output=True, timeout=10)

    def test_rejects_invalid_text_without_importing_runtime(self):
        result = self.run_request({"text": "", "language": "a", "voice": "af_heart",
                                   "staging_dir": ".", "output_name": "out.wav"})
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("invalid_text", result.stdout)

    def test_rejects_path_traversal(self):
        result = self.run_request({"text": "hello", "language": "a", "voice": "af_heart",
                                   "staging_dir": ".", "output_name": "../out.wav"})
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("invalid_output_name", result.stdout)

    def test_rejects_invalid_speed(self):
        result = self.run_request({"text": "hello", "language": "a", "voice": "af_heart",
                                   "speed": float("nan"), "staging_dir": ".",
                                   "output_name": "out.wav"})
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("invalid_speed", result.stdout)

if __name__ == "__main__":
    unittest.main()
