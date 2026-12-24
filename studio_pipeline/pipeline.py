"""Local training to C++ replay to paired RGB/depth frames, with verification."""

import argparse
import csv
import hashlib
import json
import shutil
import struct
import subprocess
import sys
from pathlib import Path

BASE = Path(__file__).resolve().parent
ROOT = BASE.parent


def run(*args):
    subprocess.run([str(a) for a in args], check=True, cwd=ROOT)


def record(label, *args):
    tool = ROOT / "build_memory.py"
    if tool.exists():
        run(sys.executable, tool, "run", label, *args)
    else:
        run(*args)


def image_header(path):
    with path.open("rb") as f:
        header = f.read(26)
    if not header.startswith(b"\x89PNG\r\n\x1a\n") or len(header) != 26:
        raise ValueError(f"Invalid frame: {path}")
    return struct.unpack(">IIBB", header[16:])


def finish(out):
    frames = json.loads((out / "camera.json").read_text())
    with (out / "trace.csv").open() as f:
        trace = list(csv.DictReader(f))
    if trace[-1]["status"] != "1" or len(frames) != (len(trace) + 4) // 5:
        raise ValueError("Incomplete simulation or camera track")
    pairs = []
    for i, item in enumerate(frames):
        tick = i * 5
        rgb = f"frames/shot_{i + 1:04d}.png"
        depth = f"depth/depth_{i + 1:04d}.png"
        if (
            item["tick"] != tick
            or item["frame"] != i + 1
            or abs(item["root"][0] - float(trace[tick]["x"])) > 1e-4
        ):
            raise ValueError(f"Misaligned camera at {i + 1}")
        if image_header(out / rgb) != (960, 540, 8, 2) or image_header(out / depth) != (960, 540, 16, 0):
            raise ValueError(f"Invalid conditioning pair at {i + 1}")
        pairs.append(
            dict(
                item,
                rgb=rgb,
                depth=depth,
                caption="Orange courier robot traversing an elevated track at sunset",
            )
        )
    (out / "frames.jsonl").write_text("".join(json.dumps(x) + "\n" for x in pairs))
    video = out / "courier.mp4"
    run(
        "ffmpeg",
        "-v",
        "error",
        "-y",
        "-framerate",
        "24",
        "-start_number",
        1,
        "-i",
        out / "frames/shot_%04d.png",
        "-frames:v",
        len(frames),
        "-an",
        "-c:v",
        "libx264",
        "-threads",
        2,
        "-pix_fmt",
        "yuv420p",
        "-crf",
        16,
        "-movflags",
        "+faststart",
        video,
    )
    streams = json.loads(
        subprocess.check_output(
            ["ffprobe", "-v", "error", "-count_frames", "-show_streams", "-of", "json", str(video)]
        )
    )["streams"]
    if (
        len(streams) != 1
        or int(streams[0]["nb_read_frames"]) != len(frames)
        or streams[0]["avg_frame_rate"] != "24/1"
    ):
        raise ValueError("Encoded shot failed verification")
    print(f"{len(pairs)} synchronized RGB and depth pairs, 24 fps. {video}")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("mode", choices=["train", "film", "finish", "all"])
    parser.add_argument("--ort-root", type=Path, help="Unpacked ONNX Runtime C++ SDK root")
    parser.add_argument("--out", type=Path, default=ROOT / "build/agent-output")
    parser.add_argument("--build", type=Path, default=ROOT / "build/studio-agent")
    args = parser.parse_args()
    out = args.out.resolve()
    build = args.build.resolve()
    if args.mode in ("train", "all"):
        if not args.ort_root or not (args.ort_root / "include/onnxruntime_cxx_api.h").is_file():
            parser.error("Provide --ort-root pointing to the extracted ONNX Runtime SDK")
        record(
            "pipeline-config",
            "cmake",
            "-S",
            BASE,
            "-B",
            build,
            "-DCMAKE_BUILD_TYPE=Release",
            f"-DORT_ROOT={args.ort_root.resolve()}",
        )
        record("pipeline-build", "cmake", "--build", build, "--config", "Release", "--parallel", "2")
        record("agent-training", sys.executable, BASE / "train.py", "--build", build, "--out", out)
        result = json.loads((out / "results.json").read_text())
        if "cpp_jump_ticks" not in result:
            raise ValueError("Missing C++ replay")
        result["model_sha256"] = hashlib.sha256((out / "jump.onnx").read_bytes()).hexdigest()
        (out / "results.json").write_text(json.dumps(result, indent=2))
    if args.mode in ("film", "all"):
        for tool in ("blender", "ffmpeg", "ffprobe"):
            if not shutil.which(tool):
                parser.error(f"{tool} must be on PATH")
        record(
            "agent-shot",
            "blender",
            "-b",
            "-t",
            "2",
            "--python-exit-code",
            1,
            "-P",
            BASE / "shot.py",
            "--",
            out,
        )
        record("agent-render", "blender", "-b", out / "shot.blend", "-t", "2", "-a")
    if args.mode != "train":
        finish(out)


if __name__ == "__main__":
    main()
