"""Build the small native bridge against the repository's existing CMake targets."""
import argparse
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
PACKAGES = HERE.parents[1] / "packages"
CHARACTER = PACKAGES / "character_generation" / "patch38"
PROCEDURAL = PACKAGES / "procedural_generation" / "patch35"


def build(folder):
    windows = sys.platform == "win32"
    subprocess.run(["cmake", "-S", CHARACTER, "-B", folder, "-DBUILD_TESTING=OFF",
                    "-DCMAKE_BUILD_TYPE=Release", *(["-A", "x64"] if windows else [])], check=True)
    subprocess.run(["cmake", "--build", folder, "--config", "Release",
                    "--target", "mtb_character_generation", "--parallel", "4"], check=True)
    source = HERE / "character_motion.cpp"
    includes = [p / "include" for p in (CHARACTER, PROCEDURAL)]
    libraries = ["mtb_character_generation", "mtb_procedural_generation"]
    if windows:
        command = ["cl", "/std:c++20", "/EHsc", "/MD", "/O2", "/W4", "/WX",
                   *[f"/I{i}" for i in includes], source,
                   *[next(folder.rglob(f"Release/{lib}.lib")) for lib in libraries],
                   "/Fe:character_motion.exe"]
    else:
        command = ["c++", "-std=c++20", "-O2", "-Wall", "-Wextra", "-Wconversion",
                   "-Wshadow", "-Werror", *[f"-I{i}" for i in includes], source,
                   *[next(folder.rglob(f"lib{lib}.a")) for lib in libraries],
                   "-o", "character_motion"]
    subprocess.run(command, cwd=folder, check=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--build-dir", type=Path, default=HERE / "build-motion")
    build(parser.parse_args().build_dir.resolve())
