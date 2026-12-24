"""Verify native playtest recordings, reconstruction and filtering with the actual DLL."""
import argparse
from pathlib import Path
from tempfile import TemporaryDirectory

from demonstrations import load_examples
from train import Simulator
from train_lab import MODES, World


def check(build, source):
    for name in ("jump", *MODES):
        world = Simulator(build) if name == "jump" else World(build, name)
        recordings = load_examples(source, name, world)
        if len(recordings) != 1 or recordings[0][0] != 1000000 or len(recordings[0][1]) != 1:
            raise RuntimeError(f"{name} expected one manual decision")
        original = (source / name / "1000000.play").read_text()
        with TemporaryDirectory() as folder:
            target = Path(folder) / name
            target.mkdir()
            sample = target / "1000000.play"
            for invalid in [original.replace(name, "other"), original + "1 0 0 0\n",
                            original.replace("\n1 ", "\n0 "), original[:25],
                            original.replace("\n1 ", "\n1 nan "), "x"*32769]:
                sample.write_text(invalid)
                if load_examples(Path(folder), name, world):
                    raise RuntimeError(f"{name} invalid recording accepted")
            sample.unlink()
            (target / "70000.play").write_text(original.replace("1000000", "70000"))
            if load_examples(Path(folder), name, world):
                raise RuntimeError("Held-out seed accepted")
        print(f"{name} live teaching verified")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("build", type=Path)
    parser.add_argument("source", type=Path)
    args = parser.parse_args()
    check(args.build, args.source)
