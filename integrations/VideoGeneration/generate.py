"""MTBStudioX Pro local video companion."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import uuid
from fractions import Fraction
from threading import Timer

MODEL = "Wan-AI/Wan2.1-T2V-1.3B-Diffusers"
REVISION = "0fad780a534b6463e45facd96134c9f345acfa5b"
WIDTH, HEIGHT, FPS = 832, 480, 15


def request(prompt, seed, frames):
    if not prompt.strip() or len(prompt) > 1500:
        raise ValueError("Enter a description of 1 to 1500 characters.")
    if not 0 <= seed < 2**32 or frames not in (49, 81):
        raise ValueError("Use a seed between 0 and 4294967295 and 49 or 81 frames.")
    return dict(prompt=prompt.strip(), seed=seed, frames=frames, width=WIDTH,
                height=HEIGHT, fps=FPS, model=MODEL, revision=REVISION,
                license="Apache-2.0", steps=30, guidance=5.0)


def infer(job):
    import torch
    if not torch.cuda.is_available() or not torch.cuda.is_bf16_supported(including_emulation=False):
        raise RuntimeError("This preset needs a CUDA GPU with native bfloat16 support.")
    from diffusers import WanPipeline, AutoencoderKLWan
    options = dict(revision=REVISION, use_safetensors=True)
    vae = AutoencoderKLWan.from_pretrained(MODEL, subfolder="vae", torch_dtype=torch.float32, **options)
    pipe = WanPipeline.from_pretrained(MODEL, vae=vae, torch_dtype=torch.bfloat16, **options)
    pipe.enable_model_cpu_offload()
    generator = torch.Generator(device="cpu").manual_seed(job["seed"])
    return pipe(prompt=job["prompt"], width=WIDTH, height=HEIGHT, num_frames=job["frames"],
                guidance_scale=job["guidance"], num_inference_steps=job["steps"],
                generator=generator, output_type="pil").frames[0]


def encode_frames(video, job, frames):
    """Stream RGB to the encoder and reject short or overlong iterators."""
    width, height, fps = job["width"], job["height"], job["fps"]
    command = ["ffmpeg", "-nostdin", "-v", "error", "-f", "rawvideo",
               "-pixel_format", "rgb24", "-video_size", f"{width}x{height}",
               "-framerate", str(fps), "-i", "pipe:0", "-an", "-c:v", "libx264",
               "-crf", "17", "-pix_fmt", "yuv420p", "-movflags", "+faststart", str(video)]
    with subprocess.Popen(command, stdin=subprocess.PIPE) as process:
        watchdog = Timer(max(120, job["frames"]*2), process.kill)
        watchdog.start()
        try:
            count = 0
            for frame in frames:
                if count >= job["frames"] or frame.size != (width, height):
                    raise ValueError("Unexpected frame count or dimensions.")
                process.stdin.write(frame.convert("RGB").tobytes())
                count += 1
            if count != job["frames"]:
                raise ValueError("Incomplete video.")
            process.stdin.close()
            if process.wait():
                raise RuntimeError("FFmpeg encoding failed or timed out.")
        except BaseException:
            process.kill()
            raise
        finally:
            watchdog.cancel()


def verify_video(video, job):
    if video.stat().st_size > 128*1024*1024:
        raise ValueError("Video exceeds the 128 MiB timeline import limit.")
    probe = subprocess.check_output(["ffprobe", "-v", "error", "-count_frames",
            "-show_entries", "stream=codec_name,width,height,nb_read_frames,pix_fmt,avg_frame_rate",
            "-of", "json", str(video)], timeout=60)
    streams = json.loads(probe)["streams"]
    if len(streams) != 1:
        raise ValueError("Expected a single video stream.")
    info = streams[0]
    if (info["codec_name"], info["width"], info["height"], int(info["nb_read_frames"]),
            info["pix_fmt"], Fraction(info["avg_frame_rate"])) != (
            "h264", job["width"], job["height"], job["frames"], "yuv420p", job["fps"]):
        raise ValueError("Encoded video failed verification.")


def publish(folder, job, frames, *, character=None):
    # Stage all files on the destination volume. Publish the directory in
    # one rename only after the encoder, decoder and metadata have succeeded.
    with tempfile.TemporaryDirectory(dir=folder) as work:
        root = Path(work) / "take"
        root.mkdir()
        video = root / "preview.mp4"
        encode_frames(video, job, frames)
        verify_video(video, job)
        with video.open("rb") as stream:
            metadata = dict(job, sha256=hashlib.file_digest(stream, "sha256").hexdigest())
        if character is not None:
            (root / "character.glb").write_bytes(character)
            metadata["character_sha256"] = hashlib.sha256(character).hexdigest()
        record = root / "generation.json"
        record.write_text(json.dumps(metadata, ensure_ascii=False, indent=2, allow_nan=False),
                          encoding="utf8")
        dest = folder / ("MTB-Video-" + uuid.uuid4().hex[:12])
        root.rename(dest)
        return dest / video.name


def worker():
    # The launcher chooses the destination. Never accept paths from job JSON.
    folder = Path.cwd()
    os.chdir(Path(__file__).resolve().parent)
    data = json.load(sys.stdin.buffer)
    if set(data) != {"prompt", "seed", "frames"}:
        raise ValueError("Unexpected worker settings.")
    job = request(data["prompt"], data["seed"], data["frames"])
    output = publish(folder, job, infer(job))
    print("Saved", output, flush=True)
    if sys.platform == "win32":
        os.startfile(str(output))


def editor():
    import tkinter as tk
    from tkinter import ttk, filedialog, messagebox
    import shutil
    root = tk.Tk()
    root.title("MTBStudioX Pro | Generate video")
    panel = ttk.Frame(root, padding=20)
    panel.pack(fill="both", expand=True)
    ttk.Label(panel, text="Describe the scene and camera movement", font=("Segoe UI", 13)).pack(anchor="w")
    prompt = tk.Text(panel, height=6, width=62, wrap="word")
    prompt.pack(fill="x", pady=10)
    settings = ttk.Frame(panel)
    settings.pack(fill="x")
    ttk.Label(settings, text="Seed").pack(side="left")
    seed = ttk.Entry(settings, width=12)
    seed.insert(0, "42")
    seed.pack(side="left", padx=8)
    ttk.Label(settings, text="Frames at 15 fps").pack(side="left")
    length = ttk.Combobox(settings, values=("49", "81"), state="readonly", width=6)
    length.current(0)
    length.pack(side="left", padx=8)
    # The launcher runs in isolated mode. Load only our sibling module.
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from camera_path import MOVES, trajectory

    def export_path():
        name = filedialog.asksaveasfilename(title="Export for VideoX-Fun", defaultextension=".txt",
                                            initialfile=move.get().replace(" ", "_") + ".txt")
        if not name:
            return
        try:
            with open(name, "x", encoding="ascii", newline="\n") as out:
                out.write(trajectory(move.get(), int(length.get())))
            status.set("Camera path saved. Use it as control_camera_txt in VideoX-Fun.")
        except FileExistsError:
            messagebox.showerror("Camera path", "Choose a new filename to preserve the original.")
        except OSError as error:
            messagebox.showerror("Camera path", str(error))

    ttk.Separator(panel).pack(fill="x", pady=12)
    ttk.Label(panel, text="Separate VideoX-Fun export · does not change the clip below").pack(anchor="w")
    row = ttk.Frame(panel)
    row.pack(fill="x", pady=5)
    move = ttk.Combobox(row, values=MOVES, state="readonly", width=16)
    move.current(0)
    move.pack(side="left")
    ttk.Button(row, text="Export camera path", command=export_path).pack(side="left", padx=8)
    status = tk.StringVar(value="Wan 2.1  ·  832 × 480  ·  Local NVIDIA GPU")
    ttk.Label(panel, textvariable=status, wraplength=450).pack(anchor="w", pady=12)
    process = None

    def poll():
        nonlocal process
        if process is None:
            return
        result = process.poll()
        if result is None:
            root.after(500, poll)
            return
        process = None
        button.config(state="normal")
        status.set("Saved. See the selected folder." if result == 0 else "Generation failed. See the console for details.")

    def cancel():
        nonlocal process
        if process is not None:
            process.kill()
            process.wait(timeout=10)
            process = None
            button.config(state="normal")
            status.set("Stopped. Check the output folder for any completed clips.")

    def start():
        nonlocal process
        try:
            job = request(prompt.get("1.0", "end-1c"), int(seed.get()), int(length.get()))
            if not all(shutil.which(tool) for tool in ("ffmpeg", "ffprobe")):
                raise ValueError("Install FFmpeg and ffprobe first.")
            folder = filedialog.askdirectory(title="Choose an output folder")
            if not folder or not messagebox.askokcancel("Generate locally",
                    "Allow model downloads from Hugging Face if needed? Your prompt stays local and is saved beside the video."):
                return
            process = subprocess.Popen([sys.executable, "-I", str(Path(__file__).resolve()), "--worker"],
                                       cwd=Path(folder).resolve(strict=True), stdin=subprocess.PIPE)
            process.stdin.write(json.dumps({k: job[k] for k in ("prompt", "seed", "frames")}).encode())
            process.stdin.close()
            button.config(state="disabled")
            status.set("Generating… See console for progress. Two-hour timeout.")
            active = process
            root.after(7200000, lambda: cancel() if process is active else None)
            poll()
        except (ValueError, OSError) as error:
            cancel()
            messagebox.showerror("Video generation", str(error))

    button = ttk.Button(panel, text="Generate and preview", command=start)
    button.pack(side="left")
    ttk.Button(panel, text="Stop", command=cancel).pack(side="right")
    root.protocol("WM_DELETE_WINDOW", lambda: (cancel(), root.destroy()))
    root.mainloop()


if __name__ == "__main__":
    worker() if sys.argv[1:] == ["--worker"] else editor()
