import subprocess
import tempfile
import unittest
import wave
from pathlib import Path
from enhance import render


class AudioSRTest(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.src = Path(temp.name) / "声 & test.wav"
        with wave.open(str(self.src), "wb") as audio:
            audio.setparams((2, 2, 16000, 0, "NONE", ""))
            audio.writeframes(b"\x00\x00\x00\x40" * 16000)
        self.original = self.src.read_bytes()

    def tearDown(self):
        self.assertEqual(self.original, self.src.read_bytes())

    def test_speech(self):
        def fake(cmd, **kw):
            self.assertEqual(cmd[cmd.index("--model_name")+1], "speech")
            self.assertTrue(kw["check"])
            self.assertEqual(kw["timeout"], 1800)
            local = cmd[cmd.index("-i")+1]
            with wave.open(local) as audio:
                self.assertEqual(audio.getnchannels(), 1)
                self.assertNotEqual(audio.readframes(1), b"\x00\x00")
            dest = Path(cmd[cmd.index("-s")+1]) / "timestamp"
            dest.mkdir(parents=True)
            subprocess.run(["ffmpeg", "-v", "error", "-i", local, "-ar", "48000",
                            str(dest / "sound.wav")], check=True)
        result = render(self.src, "speech", "cpu", fake)
        with self.assertRaises(FileExistsError):
            render(self.src, "speech", "cpu", fake)
        self.assertTrue(result.exists())

    def test_failure(self):
        def bad(cmd, **kw):
            dest = Path(cmd[cmd.index("-s")+1])
            dest.mkdir()
            (dest / "wrong.wav").write_bytes(self.original)
        for run in [bad, lambda *a, **kw: None]:
            with self.assertRaises(ValueError):
                render(self.src, "basic", "auto", run)
        self.assertEqual(list(self.src.parent.iterdir()), [self.src])


if __name__ == "__main__":
    unittest.main()
